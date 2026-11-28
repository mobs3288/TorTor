add_executable(tortor_security_tests
    security_test.cpp
    ${CMAKE_SOURCE_DIR}/src/net/policy.cpp
    ${CMAKE_SOURCE_DIR}/src/net/identity.cpp
    ${CMAKE_SOURCE_DIR}/src/crypto/win_secret.cpp
    ${CMAKE_SOURCE_DIR}/src/storage/safe_file.cpp
)
target_include_directories(tortor_security_tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/tests"
)
set_target_properties(tortor_security_tests PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(tortor_security_tests PRIVATE Qt6::Core Qt6::Network)
if(WIN32)
    target_link_libraries(tortor_security_tests PRIVATE crypt32)
endif()
add_test(NAME M1-security COMMAND tortor_security_tests)
set_tests_properties(M1-security PROPERTIES LABELS "security")
