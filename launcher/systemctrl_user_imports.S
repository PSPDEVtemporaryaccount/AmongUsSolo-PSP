    .set noreorder

    #include "pspimport.s"

    /* SystemCtrlForUser NID for the CFW Memory Stick EBOOT handoff.
       Weak import keeps the launcher loadable without this CFW module. */
    IMPORT_START "SystemCtrlForUser",0x40090000
    IMPORT_FUNC  "SystemCtrlForUser",0xABA7F1B0,sctrlKernelLoadExecVSHMs2
