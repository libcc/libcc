set(LIBCC_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")

option(USE_LIB_OPENSSL "Enable OpenSSL support" OFF)
option(USE_LIB_SQLITE3 "Enable SQLite support" OFF)
option(USE_LIB_MYSQL "Enable MySQL support" OFF)
option(USE_LIB_SQLSERVER "Enable SQL Server support" OFF)
option(USE_LIB_URL_REQUEST "Enable URL request support" OFF)
option(USE_LIB_SMTP "Enable SMTP support" OFF)
option(USE_LIB_DNS "Enable DNS support" OFF)

set(LIBCC_SOURCES
    src/crc.c
    src/UTF.c
    src/list.c
    src/queue.c
    src/hmap.c
    src/rbtree.c
    src/array.c
    src/string.c
    src/sds.c
    src/buf.c
    src/rwbuf.c
    src/uuid.c
    src/url.c
    src/rand.c
    src/ring.c
    src/logger.c
    src/cpu.c
    src/file.c
    src/snowflake.c
    src/malloc/alloc.c
    src/thread/thread.c
    src/atomic.c
    src/rwlock.c
    src/os/os.c
    src/tick.c
    src/time.c
    src/inet.c
    src/socket.c
    src/power.c
    src/misc.c
    src/GBK.c
    src/main.c
    src/event/event.c
    src/event/loop.c
    src/event/select.c
    src/event/timeout.c
    src/event/io_buffer.c
    src/event/tcp.c
)

if(WIN32)
    list(APPEND LIBCC_SOURCES
        src/os/windows/sys_time.c
        src/os/windows/sys_strptime.c
        src/os/windows/sys_windows.c
        src/os/windows/sys_mmap.c
        src/os/windows/sys_dirent.c
        src/os/windows/sys_file.c
        src/os/windows/sys_pipe.c
        src/os/windows/sys_locale.c
        src/os/windows/sys_power.c
        src/os/windows/sys_socket.c
        src/os/windows/sys_loadso.c
        src/event/windows/sys_WSA.c
        src/event/windows/sys_iocp.c
        src/event/windows/sys_io_context.c
        src/thread/windows/sys_thread.c
        src/thread/windows/sys_cond.c
        src/thread/windows/sys_mutex.c
        src/thread/windows/sys_sem.c
    )
elseif(APPLE)
    enable_language(OBJC)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        list(APPEND LIBCC_SOURCES
            src/os/unix/sys_time.c
            src/os/IOS/sys_file.m
            src/os/IOS/sys_dirent.m
            src/os/IOS/sys_ios.m
            src/os/IOS/sys_power.m
            src/os/IOS/sys_clipboard.m
            src/os/unix/sys_unix.c
            src/os/unix/sys_socket.c
            src/event/unix/sys_kqueue.c
            src/event/unix/sys_poll.c
            src/thread/pthread/sys_thread.c
            src/thread/pthread/sys_mutex.c
            src/thread/pthread/sys_cond.c
            src/thread/apple/sys_sem.c
        )
    else()
        list(APPEND LIBCC_SOURCES
            src/os/unix/sys_time.c
            src/os/OSX/sys_file.m
            src/os/OSX/sys_dirent.m
            src/os/OSX/sys_locale.m
            src/os/OSX/sys_osx.m
            src/os/OSX/sys_clipboard.m
            src/os/OSX/sys_power.m
            src/os/unix/sys_unix.c
            src/os/unix/sys_socket.c
            src/os/unix/sys_loadso.c
            src/event/unix/sys_kqueue.c
            src/thread/pthread/sys_thread.c
            src/thread/pthread/sys_cond.c
            src/thread/pthread/sys_mutex.c
            src/thread/apple/sys_sem.c
        )
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND LIBCC_SOURCES
        src/os/unix/sys_unix.c
        src/os/unix/sys_dirent.c
        src/os/unix/sys_loadso.c
        src/os/unix/sys_locale.c
        src/os/linux/sys_linux.c
        src/os/linux/sys_time.c
        src/os/linux/sys_power.c
        src/os/linux/sys_socket.c
        src/event/linux/sys_epoll.c
        src/thread/pthread/sys_thread.c
        src/thread/pthread/sys_cond.c
        src/thread/pthread/sys_mutex.c
        src/thread/pthread/sys_sem.c
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD" OR CMAKE_SYSTEM_NAME STREQUAL "OpenBSD" OR CMAKE_SYSTEM_NAME STREQUAL "NetBSD")
    list(APPEND LIBCC_SOURCES
        src/os/unix/sys_time.c
        src/os/unix/sys_unix.c
        src/os/unix/sys_dirent.c
        src/os/unix/sys_locale.c
        src/os/unix/sys_socket.c
        src/os/unix/sys_loadso.c
        src/os/unix/sys_clipboard.c
        src/event/unix/sys_kqueue.c
        src/event/unix/sys_poll.c
        src/thread/pthread/sys_thread.c
        src/thread/pthread/sys_cond.c
        src/thread/pthread/sys_mutex.c
        src/thread/pthread/sys_sem.c
    )
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

if(USE_LIB_SQLSERVER)
    list(APPEND LIBCC_SOURCES src/db/sqlsvr.c)
endif()

if(USE_LIB_SQLITE3)
    list(APPEND LIBCC_SOURCES src/db/sqlite.c)
endif()

if(USE_LIB_MYSQL)
    list(APPEND LIBCC_SOURCES src/db/mysql.c)
endif()

if(USE_LIB_URL_REQUEST)
    list(APPEND LIBCC_SOURCES
        src/gzip.c
        src/http/v2/http2.c
        src/http/v1/WS.header.c
        src/http/v1/header.c
        src/http/v1/request.parser.c
        src/http/v1/response.parser.c
        src/http/v1/request.c
        src/http/v1/request.response.c
    )
endif()

if(USE_LIB_SMTP)
    list(APPEND LIBCC_SOURCES
        src/smtp/libsmtp.c
        src/smtp/connected.c
        src/smtp/login.c
        src/smtp/from_rcpt.c
    )
endif()

if(USE_LIB_DNS)
    list(APPEND LIBCC_SOURCES src/dns/dns.c src/dns/dnss.c)
endif()

list(TRANSFORM LIBCC_SOURCES PREPEND "${LIBCC_ROOT}/")
add_library(cc ${LIBCC_SOURCES})
add_library(libcc::cc ALIAS cc)

target_include_directories(cc PUBLIC "${LIBCC_ROOT}/include")
target_compile_features(cc PUBLIC c_std_11)
set_target_properties(cc PROPERTIES
    C_EXTENSIONS ON
    POSITION_INDEPENDENT_CODE ON
)
target_compile_definitions(cc PRIVATE "_CC_PROJECT_NAME_=${PROJECT_NAME}")

if(BUILD_SHARED_LIBS)
    target_compile_definitions(cc PRIVATE _CC_USE_API_DYNAMIC_)
endif()

if(MSVC)
    target_compile_options(cc PRIVATE /W4)
else()
    target_compile_options(cc PRIVATE -Wall)
endif()

find_package(Threads REQUIRED)
target_link_libraries(cc PUBLIC Threads::Threads)
if(CMAKE_DL_LIBS)
    target_link_libraries(cc PUBLIC "${CMAKE_DL_LIBS}")
endif()

if(WIN32)
    target_link_libraries(cc PUBLIC bcrypt ws2_32 winmm dbghelp m z ucrt ole32)
elseif(APPLE)
    target_link_libraries(cc PUBLIC "-framework Foundation" "-framework CoreLocation")
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_link_libraries(cc PUBLIC "-framework Cocoa")
    endif()
else()
    target_link_libraries(cc PUBLIC m)
endif()

if(USE_LIB_OPENSSL)
    find_package(OpenSSL REQUIRED)
    target_compile_definitions(cc PRIVATE _CC_USE_OPENSSL_=1)
    target_link_libraries(cc PUBLIC OpenSSL::SSL OpenSSL::Crypto)
endif()

if(USE_LIB_SQLITE3)
    find_package(SQLite3 REQUIRED)
    target_link_libraries(cc PUBLIC SQLite::SQLite3)
endif()

if(USE_LIB_MYSQL)
    find_package(MySQL REQUIRED)
    target_link_libraries(cc PUBLIC MySQL::MySQL)
endif()

if(USE_LIB_URL_REQUEST)
    find_package(ZLIB REQUIRED)
    target_link_libraries(cc PUBLIC ZLIB::ZLIB)
endif()

if(USE_LIB_SQLSERVER AND APPLE)
    find_package(ODBC REQUIRED)
    target_compile_definitions(cc PRIVATE _CC_USE_UNIXODBC_=1)
    target_link_libraries(cc PUBLIC ODBC::ODBC)
endif()