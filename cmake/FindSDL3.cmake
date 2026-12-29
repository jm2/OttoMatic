#
# FindSDL3.cmake
#
# Lets dependencies that call find_package(SDL3) (such as Pomme) reuse the SDL3
# target this project already added with add_subdirectory(extern/SDL3).
# Without an in-tree target, fall back to the regular config-file search so a
# system or prebuilt SDL3 package still works.
#

if(TARGET SDL3::SDL3)
	set(SDL3_FOUND TRUE)
	return()
endif()

find_package(SDL3 CONFIG)
