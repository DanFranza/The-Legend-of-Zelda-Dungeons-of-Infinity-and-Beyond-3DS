/* Per-cell immutable/local geometry; moving actors live once in Game. */
#define ROOM_LOCAL_FIELDS(X) \
 X(uint8_t,tiles,[ROWS][COLS]) \
 X(DunSide,edges,[4]) \
 X(int,secret_edge,[4]) \
 X(RoomRelief,relief,) \
 X(uint8_t,torch,[ROWS][COLS]) \
 X(uint8_t,wlight,[4]) \
 X(Flicker,flick,[1 + LIGHT_FLICKERS]) \
 X(ShopSite,shops,[MAX_SHOP_SITES]) \
 X(FixedChest,fixed_chests,[MAX_FIXED_CHESTS]) \
 X(RtRect,mine_store,[MINE_STORE_COUNT]) \
 X(bool,mine_store_lower,[MINE_STORE_COUNT]) \
 X(RtRect,miner_keeper,) \
 X(bool,miner_keeper_lower,) \
 X(uint8_t,nshops,) \
 X(uint8_t,nfixed_chests,) \
 X(int,pearl_gate,) \
 X(int,key_x,) \
 X(int,key_y,) \
 X(int,key_safe_x,) \
 X(int,key_safe_y,) \
 X(int,key_pot_x,) \
 X(int,key_pot_y,) \
 X(bool,key_lower,) \
 X(int,switch_x,) \
 X(int,switch_y,) \
 X(int,switch_chest_x,) \
 X(int,switch_chest_y,) \
 X(bool,switch_door,) \
 X(uint8_t,nswitch_torches,) \
 X(uint8_t,switch_torches,[4]) \
 X(KinstoneSite,kinstone_sites,[SECRET_KINSTONE_SITES]) \
 X(int,kinstone_x,) \
 X(int,kinstone_y,) \
 X(int,nkinstone_sites,) \
 X(int,kinstone_active,) \
 X(bool,kinstone_lower,) \
 X(uint32_t,secret_room_live,)
typedef struct {
#define ROOM_DECLARE(type,name,array) type name array;
 ROOM_LOCAL_FIELDS(ROOM_DECLARE)
#undef ROOM_DECLARE
 bool blue;int cx,cy;
} RoomGeometry;
typedef struct {
 bool ready,preview;
 int level,room,count;
 uint32_t seed,revision,generation;
 RoomGeometry cells[4];
} RoomRuntime;
