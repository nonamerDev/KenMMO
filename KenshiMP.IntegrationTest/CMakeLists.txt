add_executable(KenshiMP.IntegrationTest
    main.cpp
)

target_include_directories(KenshiMP.IntegrationTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(KenshiMP.IntegrationTest PRIVATE
    KenshiMP.Common
    enet
)
if(WIN32)
    target_link_libraries(KenshiMP.IntegrationTest PRIVATE ws2_32 winmm)
else()
    target_link_libraries(KenshiMP.IntegrationTest PRIVATE Threads::Threads)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME UbuntuServer
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run_linux.py"
                "$<TARGET_FILE:KenshiMP.Server>" "$<TARGET_FILE:KenshiMP.IntegrationTest>")
    set_tests_properties(UbuntuServer PROPERTIES TIMEOUT 210)
endif()
