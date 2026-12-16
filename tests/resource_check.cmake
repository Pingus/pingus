# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

file(READ "data/levels/tutorial/basher-tutorial-grumbel.pingus" level)
file(MAKE_DIRECTORY "${OUTPUT_DIR}")

function(fixture name music)
  string(REPLACE "pingus-6.it" "${music}" contents "${level}")
  file(WRITE "${OUTPUT_DIR}/${name}.pingus" "${contents}")
endfunction()

fixture(track "pingus-6.it")
fixture(none "none")
fixture(empty "")
fixture(missing "missing.it")
fixture(invalid "README")

execute_process(COMMAND "${CHECKER}" "${OUTPUT_DIR}/track.pingus"
    "${OUTPUT_DIR}/none.pingus" "${OUTPUT_DIR}/empty.pingus"
  COMMAND_ERROR_IS_FATAL ANY)

execute_process(COMMAND "${CHECKER}" "${OUTPUT_DIR}/absent.pingus" "${OUTPUT_DIR}/missing.pingus"
    "${OUTPUT_DIR}/invalid.pingus" "${OUTPUT_DIR}/track.pingus"
  RESULT_VARIABLE status OUTPUT_VARIABLE progress ERROR_VARIABLE errors)
if(NOT status STREQUAL "1" OR NOT errors MATCHES "absent[.]pingus:"
    OR NOT errors MATCHES "missing[.]pingus: [^\n]*missing[.]it"
    OR NOT progress MATCHES "track.pingus")
  message(FATAL_ERROR "Expected a missing track and continued checking: ${status} ${progress} ${errors}")
endif()
if(SOUND AND NOT errors MATCHES "invalid[.]pingus: [^\n]*README")
  message(FATAL_ERROR "Invalid music was not diagnosed: ${errors}")
endif()
