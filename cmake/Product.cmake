# The Argussweep identities for the desktop entry, D-Bus service, helper and configuration.
set(PRODUCT_DISPLAY_NAME "Argussweep")
set(PRODUCT_SUMMARY "See what your computer is doing right now")
# The release this code is, or is going to be, and "dev" while it is not released yet; empty on main: docs/RELEASING.md.
set(PRODUCT_VERSION 1.1.0)
set(PRODUCT_VERSION_STAGE "")
set(PRODUCT_VERSION_TEXT ${PRODUCT_VERSION})  # what the programs say they are
if(PRODUCT_VERSION_STAGE)
    string(APPEND PRODUCT_VERSION_TEXT "-${PRODUCT_VERSION_STAGE}")
endif()

set(PRODUCT_APP_ID io.github.jithendiran.Argussweep)
set(PRODUCT_SERVICE_NAME io.github.jithendiran.Argussweep.Monitor1)
set(PRODUCT_SERVICE_PATH /io/github/jithendiran/Argussweep/Monitor1)
set(PRODUCT_HELPER_NAME io.github.jithendiran.Argussweep.Helper1)
set(PRODUCT_HELPER_PATH /io/github/jithendiran/Argussweep/Helper1)

# A second, separate copy for development beside the installed one: -DARGUSSWEEP_INSTANCE=Devel gives it its own D-Bus
# service name, title and settings file. Empty (the default) is the normal program. The helper keeps its name:
# it runs as root and exists only when installed.
set(ARGUSSWEEP_INSTANCE "" CACHE STRING "Name of a second, separate copy (for example Devel)")
set(PRODUCT_CONFIG_NAME "")
if(ARGUSSWEEP_INSTANCE)
    string(APPEND PRODUCT_DISPLAY_NAME " (${ARGUSSWEEP_INSTANCE})")
    string(APPEND PRODUCT_SERVICE_NAME ".${ARGUSSWEEP_INSTANCE}")
    set(PRODUCT_CONFIG_NAME "argussweep-${ARGUSSWEEP_INSTANCE}rc")
endif()
