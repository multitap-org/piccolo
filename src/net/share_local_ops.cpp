#include "share_local_ops.h"

#include "host_fs.h"
#include "net_content_path.h"

// --- One change -------------------------------------------------------------

// A file copied inside our shared folders: checked as a get from `path` and a
// put to `to`, written whole into the put's hidden part file and renamed over
// the target once it's all there, with the date it had (copies keep it).
static NetShareStatus copy_file(const NetShareFolders* folders, const LocalOp* op)
{
    std::string from;
    uint64_t size = 0;
    uint64_t mtime = 0;
    NetShareStatus status = net_share_resolve_get(folders, op->path.c_str(), &from, &size, &mtime);
    if (status != NetShareStatus::ok)
    {
        return status;
    }
    std::string target;
    std::string part;
    uint64_t already = 0;
    uint8_t flags = op->replace ? NET_SHARE_PUT_REPLACE : 0;
    status = net_share_begin_put(folders, op->to.c_str(), size, mtime, flags, &target, &part, &already);
    if (status != NetShareStatus::ok)
    {
        return status;
    }
    if (from == target)
    {
        return NetShareStatus::same;   // onto itself
    }
    // host_fs_copy keeps what is there: a part left by an earlier try goes first.
    if (!host_fs_remove_file(part.c_str()) || !host_fs_copy(from.c_str(), part.c_str()))
    {
        net_share_discard_put(part.c_str());
        return NetShareStatus::failed;
    }
    if (!net_share_finish_put(part.c_str(), target.c_str(), mtime))
    {
        return NetShareStatus::failed;
    }
    return NetShareStatus::ok;
}

NetShareStatus share_local_ops_run(const NetShareFolders* folders, const LocalOp* op,
                                   const std::vector<std::string>* busy)
{
    switch (op->kind)
    {
    case LocalOpKind::copy:
        return copy_file(folders, op);
    case LocalOpKind::rename:
        return net_share_rename(folders, op->path.c_str(), op->to.c_str(), busy);
    case LocalOpKind::remove:
        return net_share_delete(folders, op->path.c_str(), busy);
    case LocalOpKind::make_folder:
        return net_share_make_folder(folders, op->path.c_str());
    }
    return NetShareStatus::failed;
}

// --- The thread -------------------------------------------------------------

static void worker_run(ShareLocalOps* ops)
{
    std::unique_lock<std::mutex> guard(ops->lock);
    while (!ops->quit)
    {
        if (ops->queue.empty())
        {
            ops->wake.wait(guard);
            continue;
        }
        // Works on copies: the folders and the busy files may change meanwhile.
        LocalOp op = ops->queue[0];
        NetShareFolders folders = ops->folders;
        std::vector<std::string> busy = ops->busy;
        ops->working = true;
        guard.unlock();
        NetShareStatus status = share_local_ops_run(&folders, &op, &busy);
        guard.lock();
        ops->working = false;
        if (!ops->queue.empty() && ops->queue[0].id == op.id)
        {
            ops->queue.erase(ops->queue.begin());
        }
        LocalOpDone done;
        done.op = op;
        done.status = status;
        ops->done.push_back(done);
    }
}

void share_local_ops_start(ShareLocalOps* ops)
{
    if (ops->started)
    {
        return;
    }
    ops->quit = false;
    ops->worker = std::thread(worker_run, ops);
    ops->started = true;
}

void share_local_ops_stop(ShareLocalOps* ops)
{
    if (!ops->started)
    {
        return;
    }
    {
        std::lock_guard<std::mutex> guard(ops->lock);
        ops->quit = true;
        ops->queue.clear();
    }
    ops->wake.notify_all();
    if (ops->worker.joinable())
    {
        ops->worker.join();
    }
    ops->started = false;
}

void share_local_ops_set_folders(ShareLocalOps* ops, const NetShareFolders* folders)
{
    std::lock_guard<std::mutex> guard(ops->lock);
    ops->folders.roots = folders->roots;
    ops->folders.config_refused = folders->config_refused;
}

void share_local_ops_set_busy(ShareLocalOps* ops, const std::vector<std::string>* busy)
{
    std::lock_guard<std::mutex> guard(ops->lock);
    ops->busy = *busy;
}

uint32_t share_local_ops_queue(ShareLocalOps* ops, LocalOpKind kind, const char* path, const char* to, bool replace)
{
    LocalOp op;
    op.kind = kind;
    op.path = path;
    op.to = to != nullptr ? to : "";
    op.replace = replace;
    {
        std::lock_guard<std::mutex> guard(ops->lock);
        op.id = ops->next_id++;
        ops->queue.push_back(op);
    }
    ops->wake.notify_all();
    return op.id;
}

void share_local_ops_take_done(ShareLocalOps* ops, std::vector<LocalOpDone>* done)
{
    std::lock_guard<std::mutex> guard(ops->lock);
    done->clear();
    done->swap(ops->done);
}

bool share_local_ops_idle(ShareLocalOps* ops)
{
    std::lock_guard<std::mutex> guard(ops->lock);
    return ops->queue.empty() && !ops->working;
}

// --- Names typed by the user ------------------------------------------------

static char lower_ascii(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

// Windows and Android's shared storage don't tell "Game" from "game".
static bool same_name(const std::string* a, const std::string* b)
{
    if (a->size() != b->size())
    {
        return false;
    }
    for (size_t i = 0; i < a->size(); i++)
    {
        if (lower_ascii((*a)[i]) != lower_ascii((*b)[i]))
        {
            return false;
        }
    }
    return true;
}

ShareNameProblem share_name_problem(const std::string* name, const std::vector<NetShareEntry>* entries, int32_t keep)
{
    if (name->empty())
    {
        return ShareNameProblem::empty;
    }
    if (name->find('/') != std::string::npos || name->find('\\') != std::string::npos)
    {
        return ShareNameProblem::slash;
    }
    if (name->size() > SHARE_NAME_MAX)
    {
        return ShareNameProblem::too_long;
    }
    if (*name != "." && *name != ".." && (*name)[0] == '.')
    {
        return ShareNameProblem::hidden;
    }
    if (!net_content_part_is_safe(name))
    {
        return ShareNameProblem::reserved;
    }
    for (size_t i = 0; i < entries->size(); i++)
    {
        if (static_cast<int32_t>(i) != keep && same_name(&(*entries)[i].name, name))
        {
            return ShareNameProblem::exists;
        }
    }
    return ShareNameProblem::none;
}
