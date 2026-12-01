#include "share_local_ops.h"

#include <ctime>

#include "host_fs.h"
#include "net_content_path.h"

// --- One change -------------------------------------------------------------

constexpr size_t COPY_PIECE = 1024 * 1024;   // bytes read and written at a time (the bar moves each piece)

// `from` into `to` (a new file) piece by piece, counting into `progress`.
static bool copy_pieces(const char* from, const char* to, const LocalCopyProgress* progress)
{
    HostFsFile* in = host_fs_open_read(from, 0);
    if (in == nullptr)
    {
        return false;
    }
    HostFsFile* out = host_fs_open_append(to);
    if (out == nullptr)
    {
        host_fs_file_close(in);
        return false;
    }
    std::vector<uint8_t> piece(COPY_PIECE);
    bool ok = true;
    for (;;)
    {
        size_t read = 0;
        if (!host_fs_file_read(in, piece.data(), piece.size(), &read))
        {
            ok = false;
            break;
        }
        if (read == 0)
        {
            break;
        }
        if (!host_fs_file_write(out, piece.data(), read))
        {
            ok = false;
            break;
        }
        if (progress != nullptr && progress->done != nullptr)
        {
            progress->done->fetch_add(read);
        }
    }
    host_fs_file_close(in);
    return host_fs_file_close(out) && ok;
}

// The folder a part file is in (it exists once net_share_begin_put said ok).
static std::string part_folder(const std::string* part)
{
    size_t slash = part->rfind('/');
    if (slash == std::string::npos)
    {
        return ".";
    }
    return part->substr(0, slash == 0 ? 1 : slash);
}

// A file copied inside our shared folders: checked as a get from `path` and a
// put to `to`, written whole into the put's hidden part file and renamed over
// the target once it's all there, with the date it had (copies keep it).
// `parts` (may be null): the part files known, for the cap.
static NetShareStatus copy_file(const NetShareFolders* folders, const LocalOp* op, std::vector<std::string>* parts,
                                const LocalCopyProgress* progress)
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
    if (parts != nullptr)
    {
        // The part files left in our folders (stopped gets, a crash) and this
        // one together stay under the cap, as for a device's put on the host.
        std::string folder = part_folder(&part);
        status = net_share_check_parts(parts, part.c_str(), size, net_share_parts_cap(folder.c_str()));
        if (status != NetShareStatus::ok)
        {
            return status;
        }
    }
    if (progress != nullptr && progress->size != nullptr)
    {
        progress->size->store(size);
    }
    // A part left by an earlier try goes first (the copy starts over).
    if (!host_fs_remove_file(part.c_str()) || !copy_pieces(from.c_str(), part.c_str(), progress))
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
                                   const std::vector<std::string>* busy, const LocalCopyProgress* progress)
{
    return share_local_ops_run_capped(folders, op, busy, nullptr, progress);
}

NetShareStatus share_local_ops_run_capped(const NetShareFolders* folders, const LocalOp* op,
                                          const std::vector<std::string>* busy, std::vector<std::string>* parts,
                                          const LocalCopyProgress* progress)
{
    switch (op->kind)
    {
    case LocalOpKind::copy:
        return copy_file(folders, op, parts, progress);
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

// The old part files swept, with `guard` held on entry and on return; the
// disk is walked without it. The connection's copy's files are left (its
// part file is written now). No change of ours runs meanwhile (this thread).
static void sweep_run(ShareLocalOps* ops, std::unique_lock<std::mutex>* guard)
{
    std::vector<NetShareRoot> roots = ops->folders.roots;
    std::vector<std::string> busy = ops->busy;
    ops->sweep_wanted = false;
    guard->unlock();
    std::vector<std::string> kept;
    net_share_sweep_parts(&roots, static_cast<uint64_t>(std::time(nullptr)), &busy, &kept);
    ops->parts = kept;
    ops->swept_at = std::chrono::steady_clock::now();
    guard->lock();
    ops->sweeps++;
}

// A sweep once a day after the last, while there are folders to sweep.
static bool sweep_due(const ShareLocalOps* ops)
{
    if (ops->folders.roots.empty())
    {
        return false;
    }
    return ops->sweep_wanted ||
           std::chrono::steady_clock::now() - ops->swept_at >= std::chrono::seconds(NET_SHARE_PART_SWEEP_INTERVAL);
}

static void worker_run(ShareLocalOps* ops)
{
    std::unique_lock<std::mutex> guard(ops->lock);
    while (!ops->quit)
    {
        if (sweep_due(ops))
        {
            sweep_run(ops, &guard);
            continue;
        }
        if (ops->queue.empty())
        {
            if (ops->folders.roots.empty())
            {
                ops->wake.wait(guard);
            }
            else
            {
                // Woken by a change or the folders; else for the next day's sweep.
                ops->wake.wait_for(guard, ops->swept_at + std::chrono::seconds(NET_SHARE_PART_SWEEP_INTERVAL) -
                                              std::chrono::steady_clock::now());
            }
            continue;
        }
        // Works on copies: the folders and the busy files may change meanwhile.
        LocalOp op = ops->queue[0];
        NetShareFolders folders = ops->folders;
        std::vector<std::string> busy = ops->busy;
        ops->working = true;
        ops->copy_done.store(0);
        ops->copy_size.store(0);
        guard.unlock();
        LocalCopyProgress progress;
        progress.done = &ops->copy_done;
        progress.size = &ops->copy_size;
        NetShareStatus status = share_local_ops_run_capped(&folders, &op, &busy, &ops->parts, &progress);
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
    {
        std::lock_guard<std::mutex> guard(ops->lock);
        ops->folders.roots = folders->roots;
        ops->folders.config_refused = folders->config_refused;
        ops->sweep_wanted = true;
    }
    ops->wake.notify_all();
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

bool share_local_ops_copying(ShareLocalOps* ops, LocalOp* op, uint64_t* done, uint64_t* size)
{
    std::lock_guard<std::mutex> guard(ops->lock);
    if (!ops->working || ops->queue.empty() || ops->queue[0].kind != LocalOpKind::copy)
    {
        return false;
    }
    *op = ops->queue[0];
    *done = ops->copy_done.load();
    *size = ops->copy_size.load();
    return true;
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
