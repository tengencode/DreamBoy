# own_sms_demo_save, own_snes_demo_save, own_snes_superfx_save and own_snes_sa1_save (CTest): our demo runs twice on one save file. The first run starts with
# none and leaves the cartridge RAM's seconds counter in it; the second starts from it, so its picture (the counter's
# blocks) differs from the first's. Run with -DTR=<testrunner> -DROM=<the demo> -DSAVE=<file> -DFIRST=<hash>
# -DSECOND=<hash>.
file(REMOVE ${SAVE})
foreach(want ${FIRST} ${SECOND})
    execute_process(COMMAND ${TR} ${ROM} --frames 300 --save ${SAVE} --expect-hash ${want} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "run expecting ${want} failed (${result})")
    endif()
endforeach()
file(REMOVE ${SAVE})
