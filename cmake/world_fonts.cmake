# Noto Sans CJK (Chinese, Japanese and Korean in one collection: JP, KR, SC,
# TC and HK faces), SIL Open Font License 1.1, from notofonts/noto-cjk at a
# fixed commit. 19 MB: fetched once at configure time like the skies,
# checked against its SHA-256, cached in the build folder and copied next to
# every game as assets/fonts/NotoSansCJK-Regular.ttc (kke/WorldFonts.h,
# docs/LOCALIZATION.md "Fonts"). Not in the repository.
#
# -DKKE_FETCH_CJK_FONT=OFF skips it: games then use the system's CJK font
# where there is one (Windows, most Linux desktops, Android) and show boxes
# for CJK text where there is none.
option(KKE_FETCH_CJK_FONT "Download the Noto Sans CJK font collection (19 MB, OFL) the UI uses for Chinese, Japanese and Korean" ON)

set(KKE_CJK_FONT_COMMIT f8d157532fbfaeda587e826d4cd5b21a49186f7c)
set(KKE_CJK_FONT_SHA256 b76b0433203017ca80401b2ee0dd69350349871c4b19d504c34dbdd80541690a)
set(KKE_CJK_FONT_FILE "")
if(KKE_FETCH_CJK_FONT)
    set(_cjk ${CMAKE_BINARY_DIR}/_fonts/NotoSansCJK-Regular.ttc)
    if(EXISTS ${_cjk})
        file(SHA256 ${_cjk} _have)
    else()
        set(_have "")
    endif()
    if(NOT _have STREQUAL KKE_CJK_FONT_SHA256)
        message(STATUS "CJK font: downloading Noto Sans CJK (19 MB, OFL)")
        # Checked here, not with EXPECTED_HASH: a failed download (offline,
        # blocked host) leaves the system's fonts in charge, not a stopped configure.
        file(DOWNLOAD "https://raw.githubusercontent.com/notofonts/noto-cjk/${KKE_CJK_FONT_COMMIT}/Sans/OTC/NotoSansCJK-Regular.ttc" ${_cjk}.part
             STATUS _status TLS_VERIFY ON)
        list(GET _status 0 _code)
        list(GET _status 1 _reason)
        if(_code EQUAL 0)
            file(SHA256 ${_cjk}.part _got)
            if(NOT _got STREQUAL KKE_CJK_FONT_SHA256)
                set(_code 1)
                set(_reason "SHA-256 mismatch")
            endif()
        endif()
        if(_code EQUAL 0)
            file(RENAME ${_cjk}.part ${_cjk})
        else()
            file(REMOVE ${_cjk}.part)
            message(STATUS "CJK font: not downloaded (${_reason}); games use the system's CJK font where there is one")
        endif()
    endif()
    if(EXISTS ${_cjk})
        set(KKE_CJK_FONT_FILE ${_cjk})
    endif()
endif()
