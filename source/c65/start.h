//
//      How a file is started from the command line : see shared/systems/common/runtime/arguments.c.
//
#define START_RULES ".d64 .d71 .g64 : -c64 -8 %s -type load\"*\",8,1\\nrun\\n" , \
                    ".d81 : -8 %s -type run\"*\"\\n" , \
                    "* : -load %p"
