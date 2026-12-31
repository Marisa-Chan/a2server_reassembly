#pragma once

// Server flags (shared between HAT and game server/client)
#define SVF_CLOSED           0x00000001
#define SVF_PVM              0x00000002
#define SVF_MUTED            0x00000004
#define SVF_ADVPVM           0x00000040
#define SVF_ONEMAP           0x00000080
#define SVF_NOHEALING        0x00000100
#define SVF_NOOBSRV          0x00000200
#define SVF_SOFTCORE         0x00000400
#define SVF_NODROP           0x00000800
#define SVF_FNODROP          0x00001000
#define SVF_NOSAVING         0x00002000
#define SVF_SANDBOX          0x00004000
#define SVF_ENTERMAGE        0x00008000
#define SVF_ENTERWARRIOR     0x00010000
#define SVF_CAMPAIGN         0x00020000

// Server capabilities
#define SVC_DETAILED_INFO    0x00000001
#define SVC_FIXED_MAPLIST    0x00000002
#define SVC_SOFTCORE         0x00000004
#define SVC_SAVE_DATABASE    0x00000008
#define SVC_ALL              0x0000000B

#define SERVER_CAP_DETAILED_INFO SVC_DETAILED_INFO
#define SERVER_CAP_FIXED_MAPLIST SVC_FIXED_MAPLIST
#define SERVER_CAP_SOFTCORE      SVC_SOFTCORE
