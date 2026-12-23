idf_component_register(SRCS main.c tests_6502.c tests_65c02.c
                            ../../components/cpu65c02/test/dormann.c
                            ../../components/cpu65c02/test/memory_flat.c
                            ../../components/cpu65c02/test/memory_x16.c
                       INCLUDE_DIRS ../../components/cpu65c02/test
                       REQUIRES components)
