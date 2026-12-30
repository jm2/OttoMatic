cmake_policy(SET CMP0009 NEW) # standalone cmake -P does not inherit project policies

if(NOT IS_DIRECTORY "${ASSETS_DIR}/Data")
    message(FATAL_ERROR "ASSETS_DIR must contain the staged Data directory")
endif()

# Check each directory before expanding its names as CMake lists. A semicolon in
# a filename otherwise becomes a list separator before it can be validated.
function(validate_asset_names directory)
    if(IS_SYMLINK "${directory}")
        message(FATAL_ERROR "Asset directories cannot be symlinks")
    endif()
    file(GLOB unsupported "${directory}/*[;\r\n]*")
    if(NOT "${unsupported}" STREQUAL "")
        message(FATAL_ERROR "Asset paths cannot contain semicolons or line breaks")
    endif()
    file(GLOB children "${directory}/*")
    foreach(child IN LISTS children)
        if(IS_DIRECTORY "${child}")
            validate_asset_names("${child}")
        endif()
    endforeach()
endfunction()
if(ASSETS_DIR MATCHES ";")
    message(FATAL_ERROR "ASSETS_DIR cannot contain semicolons")
endif()
validate_asset_names("${ASSETS_DIR}/Data")

# Gradle leaves out files that match AGP's default ignoreAssetsPattern
# ("!.svn:!.git:!.ds_store:!*.scc:.*:<dir>_*:!CVS:!thumbs.db:!picasa.ini:!*~"),
# so the manifest and content identity must too, or first launch would try to
# extract a file that isn't in the APK. Names are compared case-insensitively, as
# AAPT does: leaving out a file that is packaged is harmless, listing one that
# isn't breaks first launch.
function(asset_is_packaged asset out_var)
    string(REPLACE "/" ";" components "${asset}")
    list(LENGTH components count)
    math(EXPR last "${count} - 1")
    set(index 0)
    foreach(name IN LISTS components)
        string(TOLOWER "${name}" lower)
        if(name MATCHES "^\\."
                OR lower STREQUAL "thumbs.db" OR lower STREQUAL "picasa.ini"
                OR lower STREQUAL "cvs" OR lower MATCHES "\\.scc$" OR name MATCHES "~$"
                OR (index LESS last AND name MATCHES "^_"))
            set(${out_var} FALSE PARENT_SCOPE)
            return()
        endif()
        math(EXPR index "${index} + 1")
    endforeach()
    set(${out_var} TRUE PARENT_SCOPE)
endfunction()

file(GLOB_RECURSE asset_files LIST_DIRECTORIES false RELATIVE "${ASSETS_DIR}" "${ASSETS_DIR}/Data/*")
list(SORT asset_files)
set(manifest "")
set(content_manifest "")
foreach(asset IN LISTS asset_files)
    if(asset STREQUAL "Data/files.txt" OR asset STREQUAL "Data/content.sha256")
        continue()
    endif()
    asset_is_packaged("${asset}" packaged)
    if(NOT packaged)
        message(STATUS "Not in the APK (AGP ignores it): ${asset}")
        continue()
    endif()
    if(asset MATCHES "[\r\n]")
        message(FATAL_ERROR "Asset paths cannot contain line breaks")
    endif()
    file(SHA256 "${ASSETS_DIR}/${asset}" digest)
    string(APPEND manifest "${asset}\n")
    string(APPEND content_manifest "${digest}  ${asset}\n")
endforeach()
string(SHA256 content_id "${content_manifest}")
file(WRITE "${ASSETS_DIR}/Data/files.txt" "${manifest}")
file(WRITE "${ASSETS_DIR}/Data/content.sha256" "${content_id}")
