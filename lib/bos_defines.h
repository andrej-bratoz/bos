#pragma once

typedef void* bos_handle_t;

#define BOS_DRIVER_DDO(x)               dv ## x ## DriverDispatchObject
#define BOS_DRIVER_DISPATCH(x)          struct dv ## x ## DriverDispatch
#define BOS_DRIVER_CREATE_DISPATCH(x)   BOS_DRIVER_DISPATCH(x) BOS_DRIVER_DDO(x)
#define BOS_DRIVER_USE_DISPATCH(x)      extern BOS_DRIVER_DISPATCH(x) BOS_DRIVER_DDO(x)

#define BOS_DRIVER_INIT_IMPL(x)         void dv__ ## x ## __ctor()
#define BOS_DRIVER_INIT(x)              dv__ ## x ## __ctor()