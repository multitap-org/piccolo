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

// A new listing (or none yet): nothing picked in it.
static void pane_unpick(SharePane* pane)
{
    pane->selected = -1;
    pane->picked.assign(pane->entries.size(), 0);
}

static void go_up(SharePane* pane)
{
    size_t slash = pane->path.rfind('/');
    pane->path = slash == std::string::npos ? std::string() : pane->path.substr(0, slash);
    pane->stale = true;
    pane_unpick(pane);
}

static void go_to(SharePane* pane, const std::string* path)
{
    pane->path = *path;
    pane->stale = true;
    pane_unpick(pane);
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

// A game's name without its extension ("Fusion" of "Fusion.gba"): what its
// saves and states are named after.
static std::string game_stem(const std::string* name)
{
    size_t dot = name->rfind('.');
    return dot == std::string::npos || dot == 0 ? *name : name->substr(0, dot);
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
    companions->stem = game_stem(name);
    for (size_t i = 0; i < roots->size(); i++)
    {
        if ((*roots)[i].kind == NetShareKind::saves || (*roots)[i].kind == NetShareKind::states)
        {
            companions->folders.push_back((*roots)[i].name);
        }
    }
    if ((remote && !browser->right_here) || local_folders == nullptr)
    {
        return;   // the other device's: a listing at a time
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

void share_browser_ask_again(ShareBrowser* browser)
{
    if (browser->remote_asked)
    {
        browser->remote_asked = false;
        browser->remote.stale = browser->remote.stale || browser->remote.waiting;
        browser->remote.waiting = false;
        browser->companions.waiting = false;
    }
}

bool share_browser_remote_wants_list(ShareBrowser* browser, bool shown, std::string* path)
{
    if (!shown || browser->remote_asked || browser->right_here)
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
    pane_unpick(pane);
    browser->same_stale = true;
    if (pane->path.empty() && status == NetShareStatus::ok)
    {
        browser->remote_roots = *entries;   // its shared folders, for the combo while it's browsed further in
    }
}

// A pane of this piccolo listed from its folders.
static void list_here(ShareBrowser* browser, SharePane* pane, const NetShareFolders* local_folders)
{
    pane->stale = false;
    pane->waiting = false;
    net_share_list(local_folders, "", &browser->local_roots);
    pane->status = net_share_list(local_folders, pane->path.c_str(), &pane->entries);
    drop_undo_files(&pane->entries);
    pane_unpick(pane);
    browser->same_stale = true;
    if (pane->status != NetShareStatus::ok && !pane->path.empty())
    {
        std::string top;
        go_to(pane, &top);   // gone meanwhile: back to the shared folders
    }
}

void share_browser_update(ShareBrowser* browser, const NetShareFolders* local_folders, const NetShareLinkStatus* link)
{
    bool connected = link != nullptr && link->state == NetShareLinkState::ready && (link->caps & NET_CAP_SHARE) != 0;
    if (browser->local.stale && local_folders != nullptr)
    {
        list_here(browser, &browser->local, local_folders);
    }
    if (browser->right_here && browser->remote.stale && local_folders != nullptr)
    {
        list_here(browser, &browser->remote, local_folders);
        browser->remote_roots = browser->local_roots;
    }
    connected = connected || browser->right_here;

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
    pane->picked.assign(pane->entries.size(), 0);
    if (index >= 0 && static_cast<size_t>(index) < pane->entries.size())
    {
        pane->picked[static_cast<size_t>(index)] = 1;
    }
    companions_start(browser, remote, local_folders);
}

void share_browser_pick(ShareBrowser* browser, bool remote, int32_t index, SharePickMode mode,
                        const NetShareFolders* local_folders)
{
    SharePane* pane = remote ? &browser->remote : &browser->local;
    browser->focus_remote = remote;
    if (index < 0 || static_cast<size_t>(index) >= pane->entries.size() || mode == SharePickMode::only)
    {
        share_browser_select(browser, remote, index, local_folders);
        return;
    }
    pane->picked.resize(pane->entries.size(), 0);
    size_t at = static_cast<size_t>(index);
    if (mode == SharePickMode::toggle)
    {
        pane->picked[at] = pane->picked[at] != 0 ? 0 : 1;
    }
    else
    {
        size_t from = pane->selected >= 0 ? static_cast<size_t>(pane->selected) : at;
        size_t low = from < at ? from : at;
        size_t high = from < at ? at : from;
        for (size_t i = 0; i < pane->picked.size(); i++)
        {
            pane->picked[i] = i >= low && i <= high ? 1 : 0;
        }
    }
    if (mode == SharePickMode::toggle || pane->selected < 0)
    {
        pane->selected = index;   // a range keeps where it started
    }
    companions_start(browser, remote, local_folders);
    if (!share_browser_companions_for(browser, remote))
    {
        browser->companions = ShareCompanions();   // looked up for the entry selected only
    }
}

static bool entry_picked(const SharePane* pane, size_t i)
{
    return i < pane->picked.size() && pane->picked[i] != 0;
}

uint32_t share_browser_picked_count(const ShareBrowser* browser, bool remote)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    uint32_t count = 0;
    for (size_t i = 0; i < pane->entries.size(); i++)
    {
        count += entry_picked(pane, i) ? 1u : 0u;
    }
    return count;
}

void share_browser_picked_paths(const ShareBrowser* browser, bool remote, std::vector<std::string>* paths)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    paths->clear();
    for (size_t i = 0; i < pane->entries.size(); i++)
    {
        if (entry_picked(pane, i))
        {
            paths->push_back(share_browser_child(&pane->path, &pane->entries[i].name));
        }
    }
}

// --- Copies -----------------------------------------------------------------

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

// The copies of the picked files from one side to the other: each to the
// same path in the other side's shared folder of its kind, or into the folder
// open in the other pane (share_paths.h); `along`: a lone game's saves and
// states go too. False: it can't be copied now (nothing picked, a folder
// picked, nowhere to put one, the other side being listed, or the saves and
// states still being looked for).
static bool copy_plan(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders,
                      std::vector<ShareCopy>* planned, bool* along)
{
    const SharePane* from = to_remote ? &browser->local : &browser->remote;
    const SharePane* to = to_remote ? &browser->remote : &browser->local;
    const std::vector<NetShareEntry>* from_roots = to_remote ? &browser->local_roots : &browser->remote_roots;
    const std::vector<NetShareEntry>* to_roots = to_remote ? &browser->remote_roots : &browser->local_roots;
    planned->clear();
    for (size_t i = 0; i < from->entries.size(); i++)
    {
        if (!entry_picked(from, i))
        {
            continue;
        }
        const NetShareEntry* file = &from->entries[i];
        if (file->kind != NetShareKind::file)
        {
            return false;   // a folder is its files, one by one
        }
        ShareCopy copy;
        copy.to_remote = to_remote;
        copy.here = browser->right_here;
        copy.from = share_browser_child(&from->path, &file->name);
        copy.size = file->size;
        copy.mtime = file->mtime;
        if (!share_paths_target(mirror_folders, from_roots, to_roots, &copy.from, &to->path, &copy.to))
        {
            return false;
        }
        planned->push_back(copy);
    }
    // With its saves and states (one game picked): wait until they've all been found.
    *along = with_companions && planned->size() == 1 && companions_for(browser, !to_remote, from);
    return !planned->empty() && !to->waiting && !(*along && share_browser_companions_looking(&browser->companions));
}

bool share_browser_can_copy(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders)
{
    std::vector<ShareCopy> planned;
    bool along = false;
    return copy_plan(browser, to_remote, with_companions, mirror_folders, &planned, &along);
}

bool share_browser_copies(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders,
                          bool move, std::vector<ShareCopy>* copies)
{
    std::vector<ShareCopy> planned;
    bool along = false;
    if (!copy_plan(browser, to_remote, with_companions, mirror_folders, &planned, &along))
    {
        return false;
    }
    size_t first = copies->size();
    for (size_t i = 0; i < planned.size(); i++)
    {
        copies->push_back(planned[i]);
    }
    if (along)
    {
        queue_companions(browser, to_remote, copies);
    }
    for (size_t i = first; i < copies->size(); i++)
    {
        (*copies)[i].here = browser->right_here;
        (*copies)[i].move = move;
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

// --- FILE MANAGER: the panes ------------------------------------------------

void share_browser_set_focus(ShareBrowser* browser, bool remote)
{
    browser->focus_remote = remote;
}

void share_browser_set_right_here(ShareBrowser* browser, bool here)
{
    share_browser_reset_remote(browser);
    browser->right_here = here;
    browser->delete_asked.clear();
}

bool share_browser_pane_here(const ShareBrowser* browser, bool remote)
{
    return !remote || browser->right_here;
}

void share_browser_folders_changed(ShareBrowser* browser)
{
    std::string top;
    go_to(&browser->local, &top);
    if (browser->right_here)
    {
        go_to(&browser->remote, &top);
    }
    browser->companions = ShareCompanions();
    browser->delete_asked.clear();
    browser->same_stale = true;
}

// --- FILE MANAGER: rename, delete, new folder --------------------------------

// The one picked entry of the pane (-1: none, or more than one).
static int32_t lone_pick(const SharePane* pane)
{
    int32_t found = -1;
    for (size_t i = 0; i < pane->entries.size(); i++)
    {
        if (entry_picked(pane, i))
        {
            if (found >= 0)
            {
                return -1;
            }
            found = static_cast<int32_t>(i);
        }
    }
    return found;
}

ShareNameProblem share_browser_name_problem(const ShareBrowser* browser, bool remote, const std::string* name,
                                            bool renaming)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    return share_name_problem(name, &pane->entries, renaming ? lone_pick(pane) : -1);
}

bool share_browser_can_rename(const ShareBrowser* browser, bool remote)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    return !pane->path.empty() && !pane->waiting && lone_pick(pane) >= 0;
}

static ShareOp op_in(const ShareBrowser* browser, bool remote, LocalOpKind kind, const std::string* path)
{
    ShareOp op;
    op.here = share_browser_pane_here(browser, remote);
    op.kind = kind;
    op.path = *path;
    return op;
}

// "SAVES/mGBA/Fusion.state1.png" with the stem "Fusion" -> the same folder,
// "<stem>.state1.png".
static std::string with_stem(const std::string* path, const std::string* old_stem, const std::string* stem)
{
    size_t slash = path->rfind('/');
    size_t name_at = slash == std::string::npos ? 0 : slash + 1;
    return path->substr(0, name_at) + *stem + path->substr(name_at + old_stem->size());
}

bool share_browser_rename(const ShareBrowser* browser, bool remote, const std::string* name,
                          std::vector<ShareOp>* ops)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    if (!share_browser_can_rename(browser, remote) ||
        share_browser_name_problem(browser, remote, name, true) != ShareNameProblem::none)
    {
        return false;
    }
    int32_t index = lone_pick(pane);
    std::string path = share_browser_child(&pane->path, &pane->entries[static_cast<size_t>(index)].name);
    ShareOp op = op_in(browser, remote, LocalOpKind::rename, &path);
    op.to = share_browser_child(&pane->path, name);
    ops->push_back(op);
    // Its saves and states, when it's the game they were all found for
    // (Andrés, 2026-12-01: rename-companions).
    const ShareCompanions* companions = &browser->companions;
    if (pane->entries[static_cast<size_t>(index)].kind != NetShareKind::file ||
        !companions_for(browser, remote, pane) || share_browser_companions_looking(companions))
    {
        return true;
    }
    std::string stem = game_stem(name);
    if (stem == companions->stem)
    {
        return true;   // only the extension changed: the core still finds them
    }
    for (size_t i = 0; i < companions->files.size(); i++)
    {
        ShareOp along = op_in(browser, remote, LocalOpKind::rename, &companions->files[i].path);
        along.to = with_stem(&along.path, &companions->stem, &stem);
        ops->push_back(along);
    }
    return true;
}

bool share_browser_can_make_folder(const ShareBrowser* browser, bool remote)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    return !pane->path.empty() && !pane->waiting && pane->status == NetShareStatus::ok;
}

bool share_browser_make_folder(const ShareBrowser* browser, bool remote, const std::string* name,
                               std::vector<ShareOp>* ops)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    if (!share_browser_can_make_folder(browser, remote) ||
        share_browser_name_problem(browser, remote, name, false) != ShareNameProblem::none)
    {
        return false;
    }
    std::string path = share_browser_child(&pane->path, name);
    ops->push_back(op_in(browser, remote, LocalOpKind::make_folder, &path));
    return true;
}

bool share_browser_can_delete(const ShareBrowser* browser, bool remote)
{
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    return !pane->path.empty() && !pane->waiting && share_browser_picked_count(browser, remote) > 0;
}

void share_browser_ask_delete(ShareBrowser* browser, bool remote, bool with_companions)
{
    browser->delete_asked.clear();
    if (!share_browser_can_delete(browser, remote))
    {
        return;
    }
    std::vector<std::string> paths;
    share_browser_picked_paths(browser, remote, &paths);
    for (size_t i = 0; i < paths.size(); i++)
    {
        browser->delete_asked.push_back(op_in(browser, remote, LocalOpKind::remove, &paths[i]));
    }
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    const ShareCompanions* companions = &browser->companions;
    if (with_companions && paths.size() == 1 && companions_for(browser, remote, pane) &&
        !share_browser_companions_looking(companions))
    {
        for (size_t i = 0; i < companions->files.size(); i++)
        {
            browser->delete_asked.push_back(op_in(browser, remote, LocalOpKind::remove, &companions->files[i].path));
        }
    }
}

void share_browser_answer_delete(ShareBrowser* browser, bool yes, std::vector<ShareOp>* ops)
{
    if (yes)
    {
        for (size_t i = 0; i < browser->delete_asked.size(); i++)
        {
            ops->push_back(browser->delete_asked[i]);
        }
    }
    browser->delete_asked.clear();
}

ShareOp share_browser_move_source(const ShareBrowser* browser, const ShareCopy* copy)
{
    ShareOp op;
    // From this piccolo when it went to the other side, or when both ends are here.
    (void)browser;
    op.here = copy->to_remote || copy->here;
    op.kind = LocalOpKind::remove;
    op.path = copy->from;
    return op;
}

void share_browser_op_done(ShareBrowser* browser, NetShareStatus status, const std::string* message)
{
    if (status == NetShareStatus::ok)
    {
        browser->local.stale = true;
        browser->remote.stale = true;
        browser->companions = ShareCompanions();
        return;
    }
    browser->message = *message;
}

// --- FILE MANAGER: MOVE -----------------------------------------------------

void share_browser_move_started(ShareBrowser* browser, const ShareCopy* copy)
{
    browser->moves.push_back(*copy);
}

static int32_t move_index(const ShareBrowser* browser, bool to_remote, const std::string* from, const std::string* to)
{
    for (size_t i = 0; i < browser->moves.size(); i++)
    {
        const ShareCopy* move = &browser->moves[i];
        if (move->to_remote == to_remote && move->from == *from && move->to == *to)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

bool share_browser_is_move(const ShareBrowser* browser, bool to_remote, const std::string* from, const std::string* to)
{
    return move_index(browser, to_remote, from, to) >= 0;
}

bool share_browser_move_ended(ShareBrowser* browser, bool to_remote, const std::string* from, const std::string* to,
                              NetShareStatus status, std::vector<ShareOp>* ops)
{
    int32_t index = move_index(browser, to_remote, from, to);
    if (index < 0)
    {
        return false;
    }
    ShareCopy move = browser->moves[static_cast<size_t>(index)];
    browser->moves.erase(browser->moves.begin() + index);
    if (status == NetShareStatus::ok)
    {
        ops->push_back(share_browser_move_source(browser, &move));
    }
    return true;
}
