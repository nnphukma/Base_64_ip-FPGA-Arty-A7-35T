

proc generate {drv_handle} {
	xdefine_include_file $drv_handle "xparameters.h" "base64_ip" "NUM_INSTANCES" "DEVICE_ID"  "C_S_AXI_BASEADDR" "C_S_AXI_HIGHADDR"
}
