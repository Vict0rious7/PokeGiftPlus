# Writes throwaway PKCS#12 files with the OpenSSL CLI, for tls_openssl_p12. Not the user's certificate.
#   cmake -DOPENSSL=<openssl> -DOUT=<dir> -P make_test_p12.cmake
file(REMOVE_RECURSE ${OUT})
file(MAKE_DIRECTORY ${OUT})
set(SUBJ "/C=US/ST=Washington/L=Redmond/O=Throwaway Test Certificates Inc./CN=Throwaway Wii-like Test/emailAddress=test@example.invalid")
execute_process(COMMAND ${OPENSSL} req -x509 -newkey rsa:1024 -nodes -sha1 -days 3650 -subj ${SUBJ}
                        -keyout ${OUT}/key.pem -out ${OUT}/cert.pem
                RESULT_VARIABLE r OUTPUT_QUIET ERROR_QUIET)
if(NOT r EQUAL 0)
    message(FATAL_ERROR "openssl req failed")
endif()
# Same algorithms as WII_NWC_1_CERT.p12. OpenSSL 3 needs -legacy for RC2; LibreSSL and 1.1 do not know the flag.
set(LEGACY_ARGS pkcs12 -export -in ${OUT}/cert.pem -inkey ${OUT}/key.pem -passout pass:alpine
    -certpbe PBE-SHA1-RC2-40 -keypbe PBE-SHA1-3DES -macalg sha1 -iter 2048 -out ${OUT}/legacy-rc2-3des.p12)
execute_process(COMMAND ${OPENSSL} ${LEGACY_ARGS} -legacy RESULT_VARIABLE r OUTPUT_QUIET ERROR_QUIET)
if(NOT r EQUAL 0)
    execute_process(COMMAND ${OPENSSL} ${LEGACY_ARGS} RESULT_VARIABLE r OUTPUT_QUIET ERROR_QUIET)
endif()
if(NOT r EQUAL 0)
    message(WARNING "could not write the legacy p12")
endif()
execute_process(COMMAND ${OPENSSL} pkcs12 -export -in ${OUT}/cert.pem -inkey ${OUT}/key.pem -passout pass:alpine
                        -out ${OUT}/openssl-default.p12
                RESULT_VARIABLE r OUTPUT_QUIET ERROR_QUIET)
file(REMOVE ${OUT}/key.pem)
