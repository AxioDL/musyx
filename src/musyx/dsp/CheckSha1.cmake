# Fails if the file FILE does not have the checksum SHA1.
file(SHA1 "${FILE}" actual)
if (NOT actual STREQUAL SHA1)
  message(FATAL_ERROR "${FILE} has the checksum ${actual} instead of ${SHA1}")
endif ()
