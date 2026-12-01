cmake_minimum_required(VERSION 3.30)

# testcomp26 is an annotated tag; use its commit for a stable snapshot.
set(revision "7efe28dd29576b46927b7a34e8f742bd90966a75")
set(destination "${CMAKE_CURRENT_LIST_DIR}/sv-benchmarks")
set(url "https://gitlab.com/sosy-lab/benchmarking/sv-benchmarks/-/archive/${revision}/sv-benchmarks-${revision}.tar.gz?path=c")

file(MAKE_DIRECTORY "${destination}")
file(LOCK "${destination}/.fetch.lock" GUARD PROCESS TIMEOUT 0)

if(EXISTS "${destination}/c")
    if(EXISTS "${destination}/revision.txt")
        file(READ "${destination}/revision.txt" installed_revision)
        string(STRIP "${installed_revision}" installed_revision)
        if(installed_revision STREQUAL revision)
            message(STATUS "SV-Benchmarks testcomp26 already available: ${destination}/c")
            return()
        endif()
    endif()
    message(FATAL_ERROR "Unrecognized existing dataset at ${destination}/c; refusing to overwrite it")
endif()

set(staging "${destination}/.fetch")
file(REMOVE_RECURSE "${staging}")
file(MAKE_DIRECTORY "${staging}")
set(archive "${staging}/c.tar.gz")
message(STATUS "Downloading only c/ from SV-Benchmarks testcomp26 (${revision})")
file(DOWNLOAD "${url}" "${archive}"
    STATUS download_status
    TLS_VERIFY ON
    TIMEOUT 1800
    INACTIVITY_TIMEOUT 120
    SHOW_PROGRESS
)
list(GET download_status 0 download_code)
list(GET download_status 1 download_message)
if(NOT download_code EQUAL 0)
    file(REMOVE_RECURSE "${staging}")
    message(FATAL_ERROR "SV-Benchmarks download failed: ${download_message}")
endif()

file(SHA256 "${archive}" archive_hash)
message(STATUS "Extracting c/ into ${destination}")
file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${staging}/unpacked")
file(GLOB roots LIST_DIRECTORIES true "${staging}/unpacked/*")
list(LENGTH roots root_count)
if(NOT root_count EQUAL 1)
    message(FATAL_ERROR "Unexpected SV-Benchmarks archive layout in ${staging}")
endif()
list(GET roots 0 root)
if(NOT IS_DIRECTORY "${root}/c")
    message(FATAL_ERROR "SV-Benchmarks archive does not contain c/ in ${root}")
endif()

file(WRITE "${destination}/revision.txt" "${revision}\n")
file(WRITE "${destination}/archive-sha256.txt" "${archive_hash}\n")
file(RENAME "${root}/c" "${destination}/c")
file(REMOVE_RECURSE "${staging}")
message(STATUS "SV-Benchmarks testcomp26 ready: ${destination}/c")
