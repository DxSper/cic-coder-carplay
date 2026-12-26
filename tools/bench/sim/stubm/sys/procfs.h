typedef struct { unsigned vaddr; char path[1]; } procfs_debuginfo;
typedef struct { unsigned vaddr, size, flags; } procfs_mapinfo;
#define DCMD_PROC_MAPDEBUG_BASE 1
#define DCMD_PROC_MAPINFO 2
