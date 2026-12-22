    .set noreorder
    .weak sctrlKernelLoadExecVSHMs2

    #include "pspimport.s"

    IMPORT_START "SystemCtrlForUser",0x40090000
    IMPORT_FUNC  "SystemCtrlForUser",0xABA7F1B0,sctrlKernelLoadExecVSHMs2
