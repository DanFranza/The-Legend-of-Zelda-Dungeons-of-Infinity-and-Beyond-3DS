/* The in-memory profile is authoritative while SD writes are pending.
   Failed writes remain dirty and are retried at most once every two seconds.
   Slot deletion is committed before the associated profile can be written. */
static struct {
	bool users_dirty,settings_dirty,failed;
	uint8_t remove_slots;
	uint64_t retry_at,recovery_until,now;
} persistence;

static void slot_path(int slot,char out[64]){snprintf(out,64,SAVE_PATH_FORMAT,slot);}
static uint8_t saved_slots(void)
{
	uint8_t mask=0;char path[64];
	for(int i=0;i<USER_COUNT;i++){
		slot_path(i,path);
		if(durable_exists(path))mask|=(uint8_t)(1u<<i);
	}
	return mask;
}

static bool persistence_consume_tent(Game *g,const char *path,bool *loaded,bool *recovered)
{
	*loaded=save_read(g,path);
	*recovered=*loaded && durable_last_recovered();
	return *loaded && durable_remove(path);
}

static bool persistence_pending(void)
{
	return persistence.users_dirty || persistence.settings_dirty || persistence.remove_slots;
}
static void persistence_users_changed(void){persistence.users_dirty=true;}
static void persistence_settings_changed(void){persistence.settings_dirty=true;}
static void persistence_delete_slot(Ui *u,int slot)
{
	if(slot<0 || slot>=USER_COUNT)return;
	persistence.remove_slots|=(uint8_t)(1u<<slot);
	u->saves&=(uint8_t)~(1u<<slot);
}
static void persistence_recovered(uint64_t now)
{
	persistence.recovery_until=now+8000;
}

static bool persistence_flush(Ui *u,uint64_t now,bool force)
{
	persistence.now=now;
	if(!persistence_pending()){persistence.failed=false;return true;}
	if(!force && persistence.failed && now<persistence.retry_at)return false;
	for(int i=0;i<USER_COUNT;i++)if(persistence.remove_slots&(1u<<i)){
		char path[64];slot_path(i,path);
		if(durable_remove(path))persistence.remove_slots&=(uint8_t)~(1u<<i);
	}
	if(!persistence.remove_slots && persistence.users_dirty && users_save(&u->users,USERS_PATH))
		persistence.users_dirty=false;
	if(persistence.settings_dirty && ui_settings_save(u,SETTINGS_PATH))persistence.settings_dirty=false;
	persistence.failed=persistence_pending();
	if(persistence.failed)persistence.retry_at=now+2000;
	return !persistence.failed;
}

static bool persistence_can_quit(Ui *u,uint64_t now)
{
	return persistence_flush(u,now,true);
}

static bool persistence_prepare_slot(Ui *u,int slot,uint64_t now)
{
	if(slot<0 || slot>=USER_COUNT)return false;
	const unsigned bit=1u<<slot;
	/* An old deletion intent must never run after a new checkpoint has
	   already been written into the same slot. Finish it first. */
	if(persistence.remove_slots&bit)persistence_flush(u,now,true);
	return !(persistence.remove_slots&bit);
}

static void flush_stats(Ui *u,Game *g)
{
	if(u->slot<0 || u->slot>=USER_COUNT || !u->users.u[u->slot].used)return;
	/* The counters are moved exactly once into the retained in-memory
	   profile, even if persisting that profile subsequently fails. */
	users_add_stats(&u->users,u->slot,g);
	persistence_users_changed();
}

static const char *persistence_banner(void)
{
	if(persistence.failed)return "SD write failed - tap here to retry";
	if(persistence.now<persistence.recovery_until)return "Recovered saved data from a backup";
	return NULL;
}
