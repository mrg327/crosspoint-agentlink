add_executable(DrainLogTest DrainLogTest.cpp ${REPO_ROOT}/lib/DrainLog/src/Span.cpp
                            ${REPO_ROOT}/lib/DrainLog/src/SpanRing.cpp ${REPO_ROOT}/lib/DrainLog/src/Report.cpp
                            ${REPO_ROOT}/lib/DrainLog/src/SpanStore.cpp ${REPO_ROOT}/lib/DrainLog/src/Sender.cpp
                            ${REPO_ROOT}/lib/DrainLog/src/Clock.cpp)
target_include_directories(DrainLogTest PRIVATE ${REPO_ROOT}/lib/DrainLog/include)
# Report.cpp fills lib/AgentLink's PowerReport, which the Link encodes: its test target is agentlink_core.
target_link_libraries(DrainLogTest PRIVATE crosspoint_test_common agentlink_core GTest::gtest_main)
gtest_discover_tests(DrainLogTest)
