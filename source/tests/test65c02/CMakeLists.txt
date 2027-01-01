idf_component_register(SRCS main.c tests_6502.c tests_65c02.c
                            ../../shared/parts/65c02/test/dormann.c
                            ../../shared/parts/65c02/test/memory_flat.c
                            ../../shared/parts/65c02/test/memory_x16.c
                       INCLUDE_DIRS ../../shared/parts/65c02/test
                       REQUIRES components)
