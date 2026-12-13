find_package(Python3 COMPONENTS Interpreter)

foreach(name util parse multipart datatype api)
  add_executable(test_${name} test_${name}.c)
  target_link_libraries(test_${name} PRIVATE riak_objects riak_pbgen riak_warnings)
  add_test(NAME ${name} COMMAND test_${name})
endforeach()

add_executable(test_client test_client.c)
target_link_libraries(test_client PRIVATE riak CURL::libcurl json-c::json-c riak_warnings)
if(Python3_Interpreter_FOUND)
  add_test(NAME client
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub_riak.py
            $<TARGET_FILE:test_client>)
  set_tests_properties(client PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()

add_executable(test_async test_async.c)
target_link_libraries(test_async PRIVATE riak CURL::libcurl riak_warnings)
if(Python3_Interpreter_FOUND)
  add_test(NAME async
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub_riak.py
            $<TARGET_FILE:test_async>)
  set_tests_properties(async PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()

if(Python3_Interpreter_FOUND)
  file(GLOB RIAK_DOC_FILES ${PROJECT_SOURCE_DIR}/docs/*.md)
  add_test(NAME docs
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_docs.py
            ${CMAKE_C_COMPILER} ${PROJECT_SOURCE_DIR}/include $<TARGET_FILE:riak>
            ${PROJECT_SOURCE_DIR}/README.md ${RIAK_DOC_FILES})
  if(RIAK_SANITIZE STREQUAL "thread")
    set_tests_properties(docs PROPERTIES ENVIRONMENT "CHECK_DOCS_FLAGS=-fsanitize=thread")
  elseif(RIAK_SANITIZE)
    set_tests_properties(docs PROPERTIES
      ENVIRONMENT "CHECK_DOCS_FLAGS=-fsanitize=address,undefined")
  endif()
endif()

find_program(OPENSSL_EXECUTABLE openssl)
add_executable(test_tls test_tls.c)
target_link_libraries(test_tls PRIVATE riak riak_warnings)
if(Python3_Interpreter_FOUND AND OPENSSL_EXECUTABLE)
  set(RIAK_TEST_CERTS ${CMAKE_CURRENT_BINARY_DIR}/certs)
  add_test(NAME tls_certs COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/gen_certs.sh ${RIAK_TEST_CERTS})
  set_tests_properties(tls_certs PROPERTIES FIXTURES_SETUP certs)
  add_test(NAME tls
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub_riak.py --tls ${RIAK_TEST_CERTS}
            $<TARGET_FILE:test_tls>)
  set_tests_properties(tls PROPERTIES FIXTURES_REQUIRED certs SKIP_RETURN_CODE 77 TIMEOUT 60
                       ENVIRONMENT RIAK_TEST_CERTS=${RIAK_TEST_CERTS})
endif()

find_package(Threads REQUIRED)
add_executable(test_pb test_pb.c)
target_link_libraries(test_pb PRIVATE riak riak_pbgen OpenSSL::SSL ZLIB::ZLIB Threads::Threads
                      riak_warnings)
target_compile_definitions(test_pb PRIVATE _POSIX_C_SOURCE=200809L)
add_test(NAME pb COMMAND test_pb)
set_tests_properties(pb PROPERTIES TIMEOUT 60)
set(RIAK_PB_TEST_ENV LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/lsan.supp)
if(Python3_Interpreter_FOUND AND OPENSSL_EXECUTABLE)
  list(APPEND RIAK_PB_TEST_ENV RIAK_TEST_CERTS=${RIAK_TEST_CERTS})
  set_tests_properties(pb PROPERTIES FIXTURES_REQUIRED certs)
endif()
list(APPEND RIAK_PB_TEST_ENV TSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tsan.supp)
set_tests_properties(pb PROPERTIES ENVIRONMENT "${RIAK_PB_TEST_ENV}")

# Allocation failures in the library: its objects are linked with malloc()
# wrapped, which GNU ld and lld support
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(test_oom test_oom.c)
  target_link_libraries(test_oom PRIVATE riak_objects riak_pbgen Threads::Threads riak_warnings)
  target_link_options(test_oom PRIVATE -Wl,--wrap=malloc)
  target_compile_definitions(test_oom PRIVATE _POSIX_C_SOURCE=200809L)
  add_test(NAME oom COMMAND test_oom)
  set_tests_properties(oom PROPERTIES TIMEOUT 60
                       ENVIRONMENT LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/lsan.supp)
endif()

add_executable(test_threads test_threads.c)
target_link_libraries(test_threads PRIVATE riak riak_pbgen OpenSSL::SSL ZLIB::ZLIB Threads::Threads
                      riak_warnings)
target_compile_definitions(test_threads PRIVATE _POSIX_C_SOURCE=200809L)
set(RIAK_THREADS_ENV LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/lsan.supp
    TSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tsan.supp:halt_on_error=1)
if(Python3_Interpreter_FOUND)
  add_test(NAME threads
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub_riak.py
            $<TARGET_FILE:test_threads>)
  set_tests_properties(threads PROPERTIES SKIP_RETURN_CODE 77)
else()
  add_test(NAME threads COMMAND test_threads)
endif()
set_tests_properties(threads PROPERTIES TIMEOUT 120 ENVIRONMENT "${RIAK_THREADS_ENV}")

# The 2.0 entry points, called directly against the HTTP stub
add_executable(test_compat test_compat.c ${PROJECT_SOURCE_DIR}/src/compat_v2.c)
target_link_libraries(test_compat PRIVATE riak_objects riak_pbgen riak_warnings)
target_compile_definitions(test_compat PRIVATE RIAK_COMPAT_NO_SYMVER)
target_include_directories(test_compat PRIVATE ${PROJECT_SOURCE_DIR}/src)
if(Python3_Interpreter_FOUND)
  add_test(NAME compat
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub_riak.py
            $<TARGET_FILE:test_compat>)
  set_tests_properties(compat PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()

# Binary compatibility: every 2.0.0 function stays exported under LIBRIAK_2.0
if(RIAK_SYMBOL_VERSIONS AND CMAKE_OBJDUMP)
  add_test(NAME abi_symbols
    COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/abi/check_symbols.sh $<TARGET_FILE:riak>
            ${CMAKE_CURRENT_SOURCE_DIR}/abi/libriak-c-2.0.0.symbols)
endif()

add_executable(test_live test_live.c)
target_link_libraries(test_live PRIVATE riak riak_warnings)
add_test(NAME live COMMAND test_live)
# Riak checks the password of every authenticated HTTP request, which costs
# it a fraction of a second of CPU per request; over HTTPS with
# authentication the suite runs for minutes on a CI runner
set_tests_properties(live PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)

if(RIAK_FUZZ)
  add_executable(fuzz_parse fuzz_parse.c)
  target_compile_options(fuzz_parse PRIVATE -fsanitize=fuzzer)
  target_link_options(fuzz_parse PRIVATE -fsanitize=fuzzer)
  target_link_libraries(fuzz_parse PRIVATE riak_objects riak_pbgen riak_warnings)
  add_executable(fuzz_pb fuzz_pb.c)
  target_compile_options(fuzz_pb PRIVATE -fsanitize=fuzzer)
  target_link_options(fuzz_pb PRIVATE -fsanitize=fuzzer)
  target_link_libraries(fuzz_pb PRIVATE riak_objects riak_pbgen riak_warnings)
  if(TARGET riakctl_core)
    add_executable(fuzz_riakctl fuzz_riakctl.c)
    target_compile_options(fuzz_riakctl PRIVATE -fsanitize=fuzzer)
    target_link_options(fuzz_riakctl PRIVATE -fsanitize=fuzzer)
    target_link_libraries(fuzz_riakctl PRIVATE riakctl_core riak_warnings)
  endif()
endif()

# riakctl: against the stub (no Riak needed) and, with RIAK_TEST_URL, the
# demo workflow of examples/cli against a live node
if(TARGET riakctl)
  add_executable(test_riakctl test_riakctl.c)
  target_link_libraries(test_riakctl PRIVATE riakctl_core riak_warnings)
  add_test(NAME riakctl_unit COMMAND test_riakctl)
  set_tests_properties(riakctl_unit PROPERTIES TIMEOUT 60)
endif()
if(TARGET riakctl AND Python3_Interpreter_FOUND)
  add_test(NAME riakctl_cli
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub_riak.py
            sh ${CMAKE_CURRENT_SOURCE_DIR}/cli/stub.sh $<TARGET_FILE:riakctl>)
  set_tests_properties(riakctl_cli PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endif()
if(TARGET riakctl)
  add_test(NAME riakctl_live
    COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/cli/live.sh $<TARGET_FILE:riakctl>)
  set_tests_properties(riakctl_live PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endif()
