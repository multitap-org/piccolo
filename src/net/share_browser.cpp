#include "share_browser.h"

#include <cstddef>
#include <cstring>

#include "share_paths.h"
#include "state_undo.h"

// --- Paths in the shared folders --------------------------------------------

std::string share_browser_child(const std::string* path, const std::string* name)
{
    return path->empty() ? *name : *path + "/" + *name;
}

static void go_up(SharePane* pane)
{
    size_t slash = pane->path.rfind('/');
    pane->path = slash == std::string::npos ? std::string() : pane->path.substr(0, slash);
    pane->stale = true;
    pane->selected = -1;
}

static void go_to(SharePane* pane, const std::string* path)
{
    pane->path = *path;
    pane->stale = true;
    pane->selected = -1;
}

NetShareKind share_browser_root_kind(const std::vector<NetShareEntry>* roots, const std::string* path)
{
    const NetShareEntry* root = share_paths_find_root(roots, path);
    return root == nullptr ? NetShareKind::games : root->kind;
}

bool share_browser_is_folder(NetShareKind kind)
{
    return kind != NetShareKind::file;
}

// --- A game's saves and states ----------------------------------------------

static bool ends_with(const std::string* text, const char* end)
{
    size_t size = std::strlen(end);
    return text->size() >= size && text->compare(text->size() - size, size, end) == 0;
}

// UNDO SAVE STATE's files (state_undo.h) aren't shown or copied: they
// belong to this machine's slots. Dropped from every listing, either side's.
static void drop_undo_files(std::vector<NetShareEntry>* entries)
{
    for (size_t i = entries->size(); i > 0; i--)
    {
        const NetShareEntry* entry = &(*entries)[i - 1];
        if (entry->kind == NetShareKind::file && state_undo_is_undo_file(&entry->name))
        {
            entries->erase(entries->begin() + static_cast<std::ptrdiff_t>(i - 1));
        }
    }
}

// The core writes <stem>.srm, <stem>.state1, <stem>.state1.png...: one more
// extension (and the state's picture), never another game whose name only
// starts the same ("Mario.srm" isn't "Mario World.srm" nor "Mario.World.srm").
static bool belongs_to(const std::string* name, const std::string* stem)
{
    if (name->size() <= stem->size() + 1 || name->compare(0, stem->size(), *stem) != 0 ||
        (*name)[stem->size()] != '.')
    {
        return false;
    }
    std::string rest = name->substr(stem->size() + 1);
    if (ends_with(&rest, ".png"))
    {
        rest.resize(rest.size() - 4);
    }
    return !rest.empty() && rest.find('.') == std::string::npos;
}

// A listing of one of the folders the game's saves and states may be in: a
// shared folder itself (its core folders are looked at next) or a core
// folder (the game's files are kept).
static void companions_take(ShareCompanions* companions, const std::string* folder,
                            const std::vector<NetShareEntry>* entries, const std::vector<NetShareEntry>* roots)
{
    bool top = folder->find('/') == std::string::npos;
    NetShareKind kind = share_browser_root_kind(roots, folder);
    for (size_t i = 0; i < entries->size(); i++)
    {
        const NetShareEntry* entry = &(*entries)[i];
        if (entry->kind == NetShareKind::folder)
        {
            if (top)
            {
                companions->folders.push_back(share_browser_child(folder, &entry->name));
            }
            continue;
        }
        if (entry->kind != NetShareKind::file || !belongs_to(&entry->name, &companions->stem))
        {
            continue;
        }
        ShareCompanion companion;
        companion.path = share_browser_child(folder, &entry->name);
        companion.size = entry->size;
        companion.mtime = entry->mtime;
        companions->files.push_back(companion);
        if (kind == NetShareKind::saves)
        {
            companions->saves++;
        }
        else if (!ends_with(&entry->name, ".png"))
        {
            companions->states++;
        }
    }
}

// A file was selected on one side: when it's a game, look for its saves
// and states there (this side at once; the other side's folders are listed
// one at a time through share_browser_remote_wants_list).
static void companions_start(ShareBrowser* browser, bool remote, const NetShareFolders* local_folders)
{
    ShareCompanions* companions = &browser->companions;
    *companions = ShareCompanions();
    companions->remote = remote;
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    const std::vector<NetShareEntry>* roots = remote ? &browser->remote_roots : &browser->local_roots;
    if (pane->selected < 0 || static_cast<size_t>(pane->selected) >= pane->entries.size() ||
        share_browser_root_kind(roots, &pane->path) != NetShareKind::games)
    {
        return;
    }
    const std::string* name = &pane->entries[static_cast<size_t>(pane->selected)].name;
    companions->game = share_browser_child(&pane->path, name);
    size_t dot = name->rfind('.');
    companions->stem = dot == std::string::npos || dot == 0 ? *name : name->substr(0, dot);
    for (size_t i = 0; i < roots->size(); i++)
    {
        if ((*roots)[i].kind == NetShareKind::saves || (*roots)[i].kind == NetShareKind::states)
        {
            companions->folders.push_back((*roots)[i].name);
        }
    }
    if (remote || local_folders == nullptr)
    {
        return;
    }
    std::vector<NetShareEntry> entries;
    while (!companions->folders.empty())
    {
        std::string folder = companions->folders[0];
        companions->folders.erase(companions->folders.begin());
        if (net_share_list(local_folders, folder.c_str(), &entries) == NetShareStatus::ok)
        {
            companions_take(companions, &folder, &entries, roots);
        }
    }
}

// The selected file of `pane` is the game the companions were looked up for.
static bool companions_for(const ShareBrowser* browser, bool remote, const SharePane* pane)
{
    const ShareCompanions* companions = &browser->companions;
    if (companions->remote != remote || companions->game.empty() || pane->selected < 0 ||
        static_cast<size_t>(pane->selected) >= pane->entries.size())
    {
        return false;
    }
    return companions->game == share_browser_child(&pane->path, &pane->entries[static_cast<size_t>(pane->selected)].name);
}

bool share_browser_companions_for(const ShareBrowser* browser, bool remote)
{
    return companions_for(browser, remote, remote ? &browser->remote : &browser->local);
}

bool share_browser_companions_looking(const ShareCompanions* companions)
{
    return !companions->folders.empty() || companions->waiting;
}

// --- Grey marks: already on the other side ----------------------------------

static bool same_file(const NetShareEntry* a, const NetShareEntry* b)
{
    return a->kind == NetShareKind::file && b->kind == NetShareKind::file && a->mtime != 0 && a->mtime == b->mtime &&
           a->size == b->size && a->name == b->name;
}

// Once per listing (not per frame): which files of each side the other has.
static bool mark_same(SharePane* a, const SharePane* b)
{
    bool any = false;
    a->same.assign(a->entries.size(), 0);
    for (size_t i = 0; i < a->entries.size(); i++)
    {
        for (size_t j = 0; j < b->entries.size() && a->same[i] == 0; j++)
        {
            if (same_file(&a->entries[i], &b->entries[j]))
            {
                a->same[i] = 1;
                any = true;
            }
        }
    }
    return any;
}

// --- State: the listings ----------------------------------------------------

void share_browser_reset(ShareBrowser* browser)
{
    browser->local.stale = true;
    browser->remote.stale = true;
    browser->remote.waiting = false;
    // A listing asked before may never be handed in: ask again (a late
    // answer for another folder is ignored).
    browser->remote_asked = false;
    browser->companions.waiting = false;
    browser->same_stale = true;
}

void share_browser_reset_remote(ShareBrowser* browser)
{
    browser->remote = SharePane();
    browser->remote_roots.clear();
    browser->remote_asked = false;
    browser->same_stale = true;
    if (browser->companions.remote)
    {
        browser->companions = ShareCompanions();
    }
    browser->conflicts.clear();
}

bool share_browser_remote_wants_list(ShareBrowser* browser, bool shown, std::string* path)
{
    if (!shown || browser->remote_asked)
    {
        return false;
    }
    SharePane* pane = &browser->remote;
    ShareCompanions* companions = &browser->companions;
    if (pane->stale)
    {
        pane->stale = false;
        pane->waiting = true;
        *path = pane->path;
    }
    else if (companions->remote && !companions->folders.empty() && !companions->waiting)
    {
        companions->waiting = true;
        *path = companions->folders[0];
    }
    else
    {
        return false;
    }
    browser->remote_asked = true;
    return true;
}

void share_browser_set_remote_list(ShareBrowser* browser, const char* path, NetShareStatus status,
                                   const std::vector<NetShareEntry>* entries)
{
    browser->remote_asked = false;
    ShareCompanions* companions = &browser->companions;
    if (companions->remote && companions->waiting && !companions->folders.empty() && companions->folders[0] == path)
    {
        companions->waiting = false;
        std::string folder = companions->folders[0];
        companions->folders.erase(companions->folders.begin());
        if (status == NetShareStatus::ok)
        {
            companions_take(companions, &folder, entries, &browser->remote_roots);
        }
        return;
    }
    SharePane* pane = &browser->remote;
    if (!pane->waiting)
    {
        return;
    }
    pane->waiting = false;
    if (pane->path != path)
    {
        return;   // an answer for a folder we've left (the new one is listed next)
    }
    pane->status = status;
    pane->entries = *entries;
    drop_undo_files(&pane->entries);
    pane->selected = -1;
    browser->same_stale = true;
    if (pane->path.empty() && status == NetShareStatus::ok)
    {
        browser->remote_roots = *entries;   // its shared folders, for the combo while it's browsed further in
    }
}

void share_browser_update(ShareBrowser* browser, const NetShareFolders* local_folders, const NetShareLinkStatus* link)
{
    bool connected = link != nullptr && link->state == NetShareLinkState::ready && (link->caps & NET_CAP_SHARE) != 0;
    if (browser->local.stale && local_folders != nullptr)
    {
        browser->local.stale = false;
        net_share_list(local_folders, "", &browser->local_roots);
        browser->local.status = net_share_list(local_folders, browser->local.path.c_str(), &browser->local.entries);
        drop_undo_files(&browser->local.entries);
        browser->local.selected = -1;
        browser->same_stale = true;
        if (browser->local.status != NetShareStatus::ok && !browser->local.path.empty())
        {
            std::string top;
            go_to(&browser->local, &top);   // gone meanwhile: back to the shared folders
        }
    }

    if (browser->same_stale)
    {
        browser->same_stale = false;
        bool any = false;
        if (connected && !browser->remote.waiting)
        {
            any = mark_same(&browser->local, &browser->remote);
            mark_same(&browser->remote, &browser->local);
        }
        else
        {
            browser->local.same.clear();
            browser->remote.same.clear();
        }
        browser->any_same = any;
    }
}

// --- Moving and selecting ---------------------------------------------------

void share_browser_go_to(ShareBrowser* browser, bool remote, const std::string* path)
{
    go_to(remote ? &browser->remote : &browser->local, path);
}

void share_browser_go_up(ShareBrowser* browser, bool remote)
{
    go_up(remote ? &browser->remote : &browser->local);
}

void share_browser_select(ShareBrowser* browser, bool remote, int32_t index, const NetShareFolders* local_folders)
{
    SharePane* pane = remote ? &browser->remote : &browser->local;
    pane->selected = index;
    companions_start(browser, remote, local_folders);
}

// --- Copies -----------------------------------------------------------------

static const NetShareEntry* selected_file(const SharePane* pane)
{
    if (pane->selected < 0 || static_cast<size_t>(pane->selected) >= pane->entries.size())
    {
        return nullptr;
    }
    const NetShareEntry* entry = &pane->entries[static_cast<size_t>(pane->selected)];
    return entry->kind == NetShareKind::file ? entry : nullptr;
}

// The game's saves and states go into the other side's SAVES and STATES,
// under the same core folder (made there when missing): mirrored, with
// MIRROR FOLDER STRUCTURE on or off (they always landed by path).
static void queue_companions(const ShareBrowser* browser, bool to_remote, std::vector<ShareCopy>* copies)
{
    const std::vector<NetShareEntry>* from_roots = to_remote ? &browser->local_roots : &browser->remote_roots;
    const std::vector<NetShareEntry>* to_roots = to_remote ? &browser->remote_roots : &browser->local_roots;
    const ShareCompanions* companions = &browser->companions;
    for (size_t i = 0; i < companions->files.size(); i++)
    {
        const ShareCompanion* file = &companions->files[i];
        std::string to;
        if (!share_paths_mirror(from_roots, to_roots, &file->path, &to))
        {
            continue;   // the other side shares no SAVES (or STATES)
        }
        ShareCopy copy;
        copy.to_remote = to_remote;
        copy.from = file->path;
        copy.to = to;
        copy.size = file->size;
        copy.mtime = file->mtime;
        copies->push_back(copy);
    }
}

// What the copy of the selected file from `from` to the other side needs:
// the file, where it goes (to the same path in the other side's shared
// folder of its kind, or into the folder open in the other pane:
// share_paths.h), and whether its saves and states go along. False: it can't
// be copied now.
static bool copy_plan(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders,
                      const NetShareEntry** file, std::string* from_path, std::string* target, bool* along)
{
    const SharePane* from = to_remote ? &browser->local : &browser->remote;
    const SharePane* to = to_remote ? &browser->remote : &browser->local;
    const std::vector<NetShareEntry>* from_roots = to_remote ? &browser->local_roots : &browser->remote_roots;
    const std::vector<NetShareEntry>* to_roots = to_remote ? &browser->remote_roots : &browser->local_roots;
    *file = selected_file(from);
    if (*file == nullptr)
    {
        return false;
    }
    *from_path = share_browser_child(&from->path, &(*file)->name);
    if (!share_paths_target(mirror_folders, from_roots, to_roots, from_path, &to->path, target))
    {
        return false;
    }
    // With its saves and states: wait until they've all been found.
    *along = with_companions && companions_for(browser, !to_remote, from);
    return !to->waiting && !(*along && share_browser_companions_looking(&browser->companions));
}

bool share_browser_can_copy(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders)
{
    const NetShareEntry* file = nullptr;
    std::string from_path;
    std::string target;
    bool along = false;
    return copy_plan(browser, to_remote, with_companions, mirror_folders, &file, &from_path, &target, &along);
}

bool share_browser_copies(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders,
                          std::vector<ShareCopy>* copies)
{
    const NetShareEntry* file = nullptr;
    std::string from_path;
    std::string target;
    bool along = false;
    if (!copy_plan(browser, to_remote, with_companions, mirror_folders, &file, &from_path, &target, &along))
    {
        return false;
    }
    ShareCopy copy;
    copy.to_remote = to_remote;
    copy.from = from_path;
    copy.to = target;
    copy.size = file->size;
    copy.mtime = file->mtime;
    copies->push_back(copy);
    if (along)
    {
        queue_companions(browser, to_remote, copies);
    }
    return true;
}

// --- What the connection says -----------------------------------------------

void share_browser_copy_done(ShareBrowser* browser)
{
    browser->local.stale = true;   // a new file on one side
    browser->remote.stale = true;
}

void share_browser_add_conflict(ShareBrowser* browser, const ShareCopy* copy)
{
    browser->conflicts.push_back(*copy);
}

void share_browser_set_message(ShareBrowser* browser, const std::string* message)
{
    browser->message = *message;
}

void share_browser_answer_conflict(ShareBrowser* browser, ShareAnswer answer, std::vector<ShareCopy>* copies)
{
    switch (answer)
    {
    case ShareAnswer::none:
        break;
    case ShareAnswer::replace:
        if (!browser->conflicts.empty())
        {
            ShareCopy copy = browser->conflicts[0];
            copy.replace = true;
            copies->push_back(copy);
            browser->conflicts.erase(browser->conflicts.begin());
        }
        break;
    case ShareAnswer::skip:
        if (!browser->conflicts.empty())
        {
            browser->conflicts.erase(browser->conflicts.begin());
        }
        break;
    case ShareAnswer::replace_all:
        for (size_t i = 0; i < browser->conflicts.size(); i++)
        {
            ShareCopy copy = browser->conflicts[i];
            copy.replace = true;
            copies->push_back(copy);
        }
        browser->conflicts.clear();
        break;
    case ShareAnswer::skip_all:
        browser->conflicts.clear();
        break;
    }
}
