# RsWiki – RetroShare wiki plugin

A GXS wiki service, derived from the in-core **WikiPoos** service
(`CONFIG += wikipoos` / `RS_GXSWIKIPOS` / `RS_USE_WIKI`), packaged as a
loadable RetroShare plugin.

The plugin owns the whole service:

- its GXS data store (`gxs/rswiki_db`),
- the `p3Wiki` exchange service and its `RsGxsNetService` (sync state in `rswiki.cfg`),
- the **RsWiki** page in the main window, its unread-count notifier, and the
  group / page / edit / moderator dialogs.
  

<img width="1286" height="798" alt="image" src="https://github.com/user-attachments/assets/aec0722b-8e68-4fdc-9fc7-8fb0eede4bf5" />


## Features

### Wikis
- Create wikis (GXS groups) and share them with your friends; they spread
  through the RetroShare network like forums and channels
- Browse all wikis your friends share and subscribe to the ones you want
- Wiki details: name, description, distribution settings, subscriber count
- Category and tags per wiki; Browse all wikis filters by category, and
  `#tag` in the filter finds wikis by tag
- Moderators: the admin can add and remove moderators per wiki

### Pages
- Pages written in Markdown, rendered with links, RetroShare links and images
- Sub-pages, shown as a page tree in the sidebar
- Tags on pages (comma separated in the editor), shown under the title;
  clicking a tag lists every page with it
- Full edit history for every page
- New pages come from the wiki's creator identity and its moderators; new
  versions of a page also from the page's author. Each node checks this
  against the moderator list, not the wiki's publish key, so moderators work
  from their own nodes. On the admin's node, an identity that is neither the
  creator nor a moderator must be added as moderator to publish
- Edit publishes directly when you may; everyone else's change is saved as
  an edit proposal
- Proposals are listed under their version in the edit history, where a
  moderator can publish one, merge several, or restore an older version
- Pages with proposals newer than their current version show an edit icon,
  a "waiting for review" bar, and a count next to the wiki in My wikis;
  Home lists the wikis you moderate that have edits to review
- You get a notice (Home and tray) when you are made a moderator or removed
- The identity boxes start with the identity you used last
- All pages and edits are signed with a GXS identity

### Reading and finding
- Home page with your wikis, recently updated pages, your own pages
  and favorites
- Search across all pages (titles, content and tags); `#tag` finds pages
  with exactly that tag
- Page filter in each wiki's sidebar
- Unread pages are shown in bold; counts per wiki and in the RetroShare
  notification area; mark pages read or unread
- Favorites (stored locally)

### Comments
- Comment on any page with one of your identities
- Comments sync to everyone subscribed to the wiki

### Look
- Follows the active RetroShare theme (light, dark or custom stylesheet)
- Optional light skin (`gui/qss/RsWiki_light.qss`), user-overridable
- Per-theme skins via `qss/RsWiki/RsWiki_<Name>.qss`

### Technical
- Own GXS service (id `0xc6e5`), independent from the built-in WikiPoos;
  both can be enabled at the same time
- Note: the wiki database (`gxs/rswiki_db`) is not encrypted

## Independent of the built-in wiki

RsWiki does not share anything with WikiPoos, so both can be enabled at the
same time:

| | built-in WikiPoos | RsWiki plugin |
|---|---|---|
| GXS service id | `RsServiceType::WIKI` (`0x0213`) | `RS_SERVICE_TYPE_RSWIKI_PLUGIN` (`0xc6e5`) |
| service name | `gxswiki` | `rswiki` |
| database | `gxs/wiki_db` | `gxs/rswiki_db` |
| config file | `wiki.cfg` | `rswiki.cfg` |
| rsEvents type | `"GXS_WIKI"` | `"RSWIKI_PLUGIN"` |
| GUI settings group | `WikiDialog`, notify `Wiki` | `RsWikiDialog`, notify `RsWiki` |
| C++ symbols | global `rsWiki`, `p3Wiki`, `WikiDialog`, … | `namespace rswiki`; forms `Ui::RsWiki*` |

The other side of that: RsWiki wikis only sync with friends who run the RsWiki
plugin, not with nodes using the built-in WikiPoos service, and existing
`wiki_db` content is not picked up. Since the protocol is separate, the old
snapshot quirk (page text sent twice, hash tags never sent) is fixed here:
`mHashTags` is serialised properly.

## Layout

| Path | Content |
|---|---|
| `RsWikiPlugin.*` | `RsPlugin` entry point: creates the store, service and net service, provides the page |
| `interface/rsWiki.h` | public `rswiki::RsWiki` API, service id, event type name and the `rswiki::rsWiki` global |
| `services/p3RsWiki.*` | `rswiki::p3Wiki` GXS service |
| `services/rsWikiItems.*` | serialised GXS items |
| `gui/` | `WikiDialog` (main page), `WikiAddDialog`, `WikiEditDialog`, `WikiGroupDialog`, `WikiModeratorChooserDialog`, `WikiUserNotify` |

Every dialog layout is a Designer `.ui` file (`gui/RsWiki*.ui`), including the
moderators box injected into the group dialog (`RsWikiModeratorsWidget.ui`) and
the moderator chooser (`RsWikiModeratorChooserDialog.ui`).

## Building

qmake:

```
cd plugins/RsWiki
qmake RsWiki.pro
make
```

The plugin is written to `lib/`. It needs `ui_GxsGroupDialog.h` from a built
retroshare-gui (`retroshare-gui/src/temp/ui`).

CMake, standalone (Windows needs the import libraries of a RetroShare build):

```
cmake -S plugins/RsWiki -B plugins/RsWiki/build -DRS_BUILD_DIR=<RetroShare build dir>
cmake --build plugins/RsWiki/build
```

or from the super-project with `-DRS_PLUGIN_RSWIKI=ON` (opt-in, off by default).

Copy the resulting library into the RetroShare plugins directory and enable it
under *Options → Plugins*.

### Images

A wiki page is one GXS message, limited to about 199 KB, which is not enough
for many embedded images. So images are shared as files:

- An image added to a page (toolbar, paste, drag and drop) is resized to
  800x600 and about 200 KB at most, without the metadata of photos, and stored
  in the media folder `<RetroShare account folder>/RsWiki/mediacache`, named
  after its hash. The original file is not shared. The page only stores a small
  JPEG preview (up to 320×240, about 12 KB) that links to the file, so a page holds about 15 images: `[![alt](<data:image/jpeg;base64,…>)](<retroshare://file?…>)`.
- The folder is shared automatically (anonymous download and search, not
  browsable), so friends and the network can download the images from you.
- When a page is opened, its missing images are downloaded into the same
  folder, so every reader shares them too. The previews are replaced by the
  full images as soon as they are there (shown at 640x480 at most).
- **Keep all images of this wiki** (wiki menu or My wikis context menu)
  mirrors a wiki: every image of every page is downloaded and kept.
- A clean-up runs a few minutes after start and every 6 hours (or with
  **Images → Clean up now**):
  - never removes your own images or those of mirrored wikis
  - removes the images of wikis you no longer follow
  - removes images not opened for some days (default 90), and the least used
    ones while the folder is over its size limit (default 1 GB), but only when
    a file search finds at least 2 other nodes that have them
- **Images** in the home sidebar shows the folder, its size and these settings.

Images embedded directly in older pages keep working. When such a page is
opened in the editor, its embedded images (and big previews of earlier
versions) are moved to the media folder; publishing the page saves that.
Linked images larger than 25 MB are not downloaded automatically.

### Markdown

RsWiki carries its own copy of RetroShare's Markdown editor and renderer
(`gui/markdown`: `MarkdownTextEdit`, `MarkdownSyntaxHighlighter`, `RsMarkdown`,
in namespace `rswiki`), so it builds against RetroShare versions that don't
have them yet.

Pages are rendered with cmark, like RetroShare's posts, when libcmark is
installed; the build finds it on its own. Without it, Qt's own Markdown parser
(Qt >= 5.14) is used. The build prints which one it uses.

| System | Install cmark |
|---|---|
| MSYS2 | `pacman -S mingw-w64-ucrt-x86_64-cmark` (MINGW64: `mingw-w64-x86_64-cmark`) |
| Debian / Ubuntu / Kali | `sudo apt install libcmark-dev` |
| Arch Linux | `sudo pacman -S cmark` |
| macOS | `brew install cmark` |

To build without cmark although it is installed: `qmake CONFIG+=no_rswiki_cmark`
or `-DRSWIKI_USE_CMARK=OFF`. RetroShare's own `no_rs_gui_cmark` does not
switch it off: newer RetroShare sets that by default.

## Translations

RsWiki follows RetroShare's language setting. The translations are in
`lang/RsWiki_<language>.ts`, compiled to `.qm` files that are built into the
plugin (`lang/RsWiki_lang.qrc`):

- Complete in all 18 languages RetroShare offers: Catalan, Chinese, Czech,
  Danish, Dutch, Finnish, French, German, Greek, Hungarian, Italian,
  Japanese, Korean, Polish, Russian, Spanish, Swedish and Turkish.
- After changing texts in the sources: `lupdate RsWiki.pro` updates the `.ts`
  files, `lrelease RsWiki.pro` compiles them (Qt Linguist edits them).
- To try a translation without rebuilding, put `RsWiki_<language>.qm` into
  RetroShare's translation folder: it wins over the built-in one.

## Notes

- **The wiki database is not encrypted.** RetroShare opens its own GXS
  databases (forums, channels, …) with the login password as SQLCipher key,
  but plugins are not given that key (`RsPlugInInterfaces` has no password).
  So – like RetroGit – RsWiki opens `gxs/rswiki_db` with an empty key, which
  SQLCipher treats as a plain SQLite file; RetroShare logs "The database is
  not encrypted" for it. Anyone with access to the profile folder can read
  the wiki pages stored there. Encrypting it would need libretroshare to pass
  the GXS database key to plugins.
