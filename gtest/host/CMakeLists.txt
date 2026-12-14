cmake_minimum_required(VERSION 3.16)
project(AsyncGSMTests LANGUAGES CXX)
enable_testing()
if(ARDUINO_GTEST_BUILD)
    set(gt "${ARDUINO_GTEST_BUILD}/googletest-prefix/src")
    set(GTEST_INCLUDE_DIR "${gt}/googletest/googletest/include")
    set(GTEST_LIBRARY "${gt}/googletest-build/lib/libgtest.a")
    set(GTEST_MAIN_LIBRARY "${gt}/googletest-build/lib/libgtest_main.a")
endif()
find_package(GTest MODULE REQUIRED)
set(helpers "${CMAKE_CURRENT_SOURCE_DIR}/../../../arduino-helpers/src")
add_executable(async-gsm-tests ModemTest.cpp
    ../../src/command/SocketWriteSlot.cpp
    ../../src/common/GSMUtils.cpp ../../src/socket/GSMSocket.cpp
    ../../src/socket/GSMSocketManager.cpp ../../src/socket/SocketArray.cpp
    ../../src/GSMSerialModem.cpp ../../src/GSMModemManager.cpp
    ../../src/quectel/QuectelGSMModemManager.cpp
    ${helpers}/common/Timer.cpp ${helpers}/common/Util.cpp
    ${helpers}/serial/BaseSerialHandler.cpp ${helpers}/serial/SerialCharResponseHandler.cpp)
target_compile_features(async-gsm-tests PRIVATE cxx_std_17)
target_compile_definitions(async-gsm-tests PRIVATE ARDUINO_TEST=1)
target_include_directories(async-gsm-tests PRIVATE . ../../src ${helpers})
target_link_libraries(async-gsm-tests PRIVATE GTest::Main GTest::GTest)
include(GoogleTest)
gtest_discover_tests(async-gsm-tests NO_PRETTY_VALUES PROPERTIES TIMEOUT 10)

# Check the command names declared in the library, excluding incoming events.
file(GLOB_RECURSE headers CONFIGURE_DEPENDS "../../src/*.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${headers} "${CMAKE_CURRENT_SOURCE_DIR}/ModemReplies.h")
file(STRINGS ModemReplies.h exchanges REGEX "AT[+]")
string(REGEX MATCHALL "AT[+][A-Z0-9]+" mocked "${exchanges}")
foreach(header IN LISTS headers)
    file(STRINGS "${header}" declarations REGEX "^[ \t]*constexpr char .*=[ \t]*\"[+][A-Z0-9]+\"")
    foreach(declaration IN LISTS declarations)
        if(declaration MATCHES "EVENT|RESPONSE")
            continue()
        endif()
        string(REGEX MATCH "[+][A-Z0-9]+" command "${declaration}")
        if(NOT "AT${command}" IN_LIST mocked)
            message(FATAL_ERROR "Missing AT${command} in ModemReplies.h (declared in ${header})")
        endif()
    endforeach()
endforeach()
list(REMOVE_DUPLICATES mocked)
list(LENGTH mocked mock_count)
message(STATUS "AT response fixtures: ${mock_count} distinct AT+ commands")
