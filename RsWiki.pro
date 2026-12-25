!include("../Common/retroshare_plugin.pri"): error("Could not include file ../Common/retroshare_plugin.pri")

# Generated files must never be shared between Qt major versions or build modes.
CONFIG(debug, debug|release) {
	RSWIKI_BUILD_MODE = debug
} else {
	RSWIKI_BUILD_MODE = release
}
RSWIKI_GENERATED_DIR = $$OUT_PWD/temp/qt$${QT_MAJOR_VERSION}/$${RSWIKI_BUILD_MODE}
OBJECTS_DIR = $$RSWIKI_GENERATED_DIR/obj
MOC_DIR = $$RSWIKI_GENERATED_DIR/moc
RCC_DIR = $$RSWIKI_GENERATED_DIR/qrc
UI_DIR = $$RSWIKI_GENERATED_DIR/ui

greaterThan(QT_MAJOR_VERSION, 4) {
	# Qt 5 and Qt 6
	QT += widgets
}

############################ RsWiki own version ##################################
# Version numbers are in rswiki_version.h.in; the git commit is read here.
RSWIKI_GIT_REV = 0000000
exists($$PWD/.git/HEAD) {
	RSWIKI_GIT_SHA = $$cat($$PWD/.git/HEAD)
	contains(RSWIKI_GIT_SHA, "ref:"): RSWIKI_GIT_SHA = $$cat($$PWD/.git/$$last(RSWIKI_GIT_SHA))
	!isEmpty(RSWIKI_GIT_SHA): RSWIKI_GIT_REV = $$str_member($$RSWIKI_GIT_SHA, 0, 6)
	# re-run qmake on the next "make" after a commit, pull or checkout
	QMAKE_INTERNAL_INCLUDED_FILES += $$PWD/.git/HEAD $$PWD/.git/logs/HEAD
}
QMAKE_SUBSTITUTES += rswiki_version.h.in
INCLUDEPATH += $$OUT_PWD

CONFIG += qt uic qrc resources
CONFIG += c++17
DESTDIR = lib
TARGET = RsWiki

# RsWiki runs its own GXS service (own service id, database, config and event
# type, code in namespace rswiki), so it can coexist with the in-core
# WikiPoos service (CONFIG += wikipoos / RS_USE_WIKI).

INCLUDEPATH += $$PWD
DEPENDPATH  += $$PWD

# ui_GxsGroupDialog.h (WikiGroupDialog derives from GxsGroupDialog)
DEPENDPATH  += ../../retroshare-gui/src/temp/ui ../../libretroshare/src
INCLUDEPATH += ../../retroshare-gui/src/temp/ui ../../libretroshare/src
INCLUDEPATH += ../../../Build/retroshare-gui/src/temp/ui
INCLUDEPATH += ../../retroshare-gui/src/retroshare-gui

INCLUDEPATH += ../../rapidjson-1.1.0

#################################### Windows #####################################

win32 {
	# Use the toolchain's CRT, matching RetroShare.
}

QMAKE_CXXFLAGS *= -Wall

# Keep the library loaded when RetroShare dlclose()s it at shutdown (the
# Windows build pins itself in RsWikiPlugin.cpp).
linux-*|freebsd-*|openbsd-* {
	QMAKE_LFLAGS += -Wl,-z,nodelete
}

# RapidJSON 1.1.0 contains an assignment operator that modifies const members.
# GCC 15 checks this eagerly in template bodies, even when it is never used.
greaterThan(QMAKE_GCC_MAJOR_VERSION, 14) {
	QMAKE_CXXFLAGS += -Wno-template-body
}

# Markdown rendering: RsWiki carries its own copy of RetroShare's Markdown
# editor and renderer (gui/markdown), so it builds against RetroShare versions
# without them. Pages are rendered with cmark, like RetroShare's posts, when
# libcmark is installed, otherwise with Qt's own Markdown parser (Qt >= 5.14):
#   MSYS2:          pacman -S mingw-w64-ucrt-x86_64-cmark  (or mingw-w64-x86_64-cmark)
#   Debian/Ubuntu:  sudo apt install libcmark-dev
#   Arch Linux:     sudo pacman -S cmark
#   macOS:          brew install cmark
# CONFIG+=no_rswiki_cmark never uses cmark, CONFIG+=rswiki_cmark always links
# it (-lcmark), even when not detected. RetroShare's own no_rs_gui_cmark is not
# followed: newer retroshare.pri sets it by default (cmark is opt-in there).
!no_rswiki_cmark:!rswiki_cmark {
	# pkg-config: Linux, BSD, macOS
	unix:!android {
		CONFIG *= link_pkgconfig
		packagesExist(libcmark): CONFIG *= rswiki_cmark rswiki_cmark_pkgconfig
	}

	# the header next to the toolchain (MSYS2 installs it beside Qt) ...
	!rswiki_cmark:exists($$[QT_INSTALL_PREFIX]/include/cmark.h): CONFIG *= rswiki_cmark

	# ... or Homebrew / a manual install
	!rswiki_cmark {
		for(prefix, $$list(/opt/homebrew /usr/local)) {
			!rswiki_cmark:exists($$prefix/include/cmark.h) {
				CONFIG *= rswiki_cmark
				RSWIKI_CMARK_PREFIX = $$prefix
			}
		}
	}
}

no_rswiki_cmark: CONFIG -= rswiki_cmark

# Objects built with and without cmark are kept apart: make does not see a
# changed DEFINES, and an old object would still call cmark (link errors).
rswiki_cmark {
	OBJECTS_DIR = $$RSWIKI_GENERATED_DIR/obj-cmark
} else {
	OBJECTS_DIR = $$RSWIKI_GENERATED_DIR/obj-qtmarkdown
}

rswiki_cmark {
	message("RsWiki: rendering Markdown with cmark")
	DEFINES *= RSWIKI_USE_CMARK
	rswiki_cmark_pkgconfig {
		PKGCONFIG *= libcmark
	} else {
		!isEmpty(RSWIKI_CMARK_PREFIX) {
			INCLUDEPATH *= $$RSWIKI_CMARK_PREFIX/include
			LIBS *= -L$$RSWIKI_CMARK_PREFIX/lib
		}
		LIBS *= -lcmark
	}
} else {
	message("RsWiki: cmark not found, rendering Markdown with Qt")
}

################################### HEADERS & SOURCES #############################

SOURCES = RsWikiPlugin.cpp \
          services/p3RsWiki.cc \
          services/rsWikiItems.cc \
          gui/WikiDialog.cpp \
          gui/WikiSpaceCard.cpp \
          gui/WikiCommentItem.cpp \
          gui/WikiEditDialog.cpp \
          gui/WikiGroupDialog.cpp \
          gui/WikiModeratorChooserDialog.cpp \
          gui/WikiUserNotify.cpp \
          gui/WikiMediaCache.cpp \
          gui/WikiMediaDialog.cpp \
          gui/markdown/MarkdownTextEdit.cpp \
          gui/markdown/MarkdownSyntaxHighlighter.cpp \
          gui/markdown/RsMarkdown.cpp

HEADERS = RsWikiPlugin.h \
          interface/rsWiki.h \
          services/p3RsWiki.h \
          services/rsWikiItems.h \
          gui/WikiDialog.h \
          gui/WikiStyle.h \
          gui/WikiSpaceCard.h \
          gui/WikiCommentItem.h \
          gui/WikiEditDialog.h \
          gui/WikiGroupDialog.h \
          gui/WikiModeratorChooserDialog.h \
          gui/WikiUserNotify.h \
          gui/WikiMediaCache.h \
          gui/WikiMediaDialog.h \
          gui/markdown/MarkdownTextEdit.h \
          gui/markdown/MarkdownSyntaxHighlighter.h \
          gui/markdown/RsMarkdown.h

FORMS += gui/RsWikiDialog.ui \
         gui/RsWikiSpaceCard.ui \
         gui/RsWikiCommentItem.ui \
         gui/RsWikiEditDialog.ui \
         gui/RsWikiModeratorsWidget.ui \
         gui/RsWikiModeratorChooserDialog.ui \
         gui/RsWikiMediaDialog.ui

RESOURCES = gui/RsWiki_images.qrc
RESOURCES += lang/RsWiki_lang.qrc

# Translations: "lupdate RsWiki.pro" updates the .ts files from the sources,
# "lrelease RsWiki.pro" compiles them into the .qm files that
# lang/RsWiki_lang.qrc builds into the plugin (as in RetroChess).
TRANSLATIONS += \
			lang/RsWiki_af.ts \
			lang/RsWiki_ar.ts \
			lang/RsWiki_bg.ts \
			lang/RsWiki_ca_ES.ts \
			lang/RsWiki_cs.ts \
			lang/RsWiki_cy.ts \
			lang/RsWiki_da.ts \
			lang/RsWiki_de.ts \
			lang/RsWiki_el.ts \
			lang/RsWiki_en.ts \
			lang/RsWiki_es.ts \
			lang/RsWiki_et.ts \
			lang/RsWiki_fi.ts \
			lang/RsWiki_fr.ts \
			lang/RsWiki_ga.ts \
			lang/RsWiki_hr.ts \
			lang/RsWiki_hu.ts \
			lang/RsWiki_it.ts \
			lang/RsWiki_ja_JP.ts \
			lang/RsWiki_ko.ts \
			lang/RsWiki_lt.ts \
			lang/RsWiki_lv.ts \
			lang/RsWiki_mt.ts \
			lang/RsWiki_nb.ts \
			lang/RsWiki_nl.ts \
			lang/RsWiki_pl.ts \
			lang/RsWiki_pt.ts \
			lang/RsWiki_ro.ts \
			lang/RsWiki_ru.ts \
			lang/RsWiki_sk.ts \
			lang/RsWiki_sl.ts \
			lang/RsWiki_sr.ts \
			lang/RsWiki_sv.ts \
			lang/RsWiki_tr.ts \
			lang/RsWiki_zh_CN.ts \
			lang/RsWiki_zh_TW.ts
