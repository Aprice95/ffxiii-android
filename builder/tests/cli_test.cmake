# End-to-end tests for ffx-build. Run as:
#   cmake -DFFX_BUILD=<ffx-build> -DMAKE_FIXTURE=<ffx_make_fixture> -DWORK=<dir> -DCASE=<name> -P cli_test.cmake

set(DISC "${WORK}/Final Fantasy XIII (USA, Canada)")
set(MANIFEST "${WORK}/manifest.json")

function(run expected_code expected_regex)
  execute_process(COMMAND ${ARGN}
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT code STREQUAL "${expected_code}")
    message(FATAL_ERROR "`${ARGN}` exited ${code}, expected ${expected_code}\nstdout:\n${out}\nstderr:\n${err}")
  endif()
  if(expected_regex AND NOT out MATCHES "${expected_regex}")
    message(FATAL_ERROR "`${ARGN}` stdout did not match '${expected_regex}':\n${out}")
  endif()
endfunction()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
run(0 "" ${MAKE_FIXTURE} "${DISC}")

if(CASE STREQUAL "usage")
  run(2 "" ${FFX_BUILD})
  run(2 "" ${FFX_BUILD} manifest)
  run(2 "" ${FFX_BUILD} bogus)
elseif(CASE STREQUAL "sfo")
  run(0 "TITLE_ID=BLUS30416" ${FFX_BUILD} sfo "${DISC}/PS3_GAME/PARAM.SFO")
  run(2 "" ${FFX_BUILD} sfo "${WORK}/missing.sfo")
elseif(CASE STREQUAL "manifest")
  run(0 "" ${FFX_BUILD} manifest create "${DISC}" -o "${MANIFEST}")
  run(0 "^OK\n$" ${FFX_BUILD} manifest verify "${MANIFEST}" "${DISC}")
  run(0 "^OK\n$" ${FFX_BUILD} manifest verify "${MANIFEST}" "${DISC}" --full)
  file(WRITE "${DISC}/PS3_GAME/USRDIR/data/a.dat" "x")
  run(1 "size-mismatch: PS3_GAME/USRDIR/data/a.dat" ${FFX_BUILD} manifest verify "${MANIFEST}" "${DISC}")
  file(REMOVE "${DISC}/PS3_GAME/USRDIR/data/b.dat")
  run(1 "missing: PS3_GAME/USRDIR/data/b.dat" ${FFX_BUILD} manifest verify "${MANIFEST}" "${DISC}")
else()
  message(FATAL_ERROR "unknown CASE ${CASE}")
endif()
