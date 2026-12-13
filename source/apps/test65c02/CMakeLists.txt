idf_component_register(SRCS main.c tests_6502.c tests_65c02.c
                            ../../library/cpu65c02/test/dormann.c
                            ../../library/cpu65c02/test/memory_flat.c
                            ../../library/cpu65c02/test/memory_x16.c
                       INCLUDE_DIRS ../../library/cpu65c02/test
                       REQUIRES library)
