/* Character sheets can still be read by the previous asynchronous frame.
   This helper is called only outside a frame, and waits only when replacing
   an actual sheet. A failed barrier leaves the current resource intact. */
static int character_failed_look=-1;
static unsigned character_retry_at;

static bool character_gpu_idle(void)
{
	/* FrameBegin waits for the previous command queue. The matching empty
	   FrameEnd closes the public API scope; it references no old textures. */
	if(!C3D_FrameBegin(0))return false;
	C3D_FrameEnd(0);
	return true;
}

static bool load_character(int character,int tunic)
{
	if(character<0 || character>=CHARACTER_COUNT || tunic<0 || tunic>MAX_TUNIC)character=tunic=0;
	const int wanted=character*(MAX_TUNIC+1)+tunic;
	if(wanted==g_look && (wanted==0 || g_chars))return true;
	if(wanted==character_failed_look && (int)(g_tick-character_retry_at)<0)return false;
	if(g_chars){
		if(!character_gpu_idle())return false;
		C2D_SpriteSheetFree(g_chars);g_chars=NULL;
		C2D_Prepare(); /* invalidate the old texture pointer cached by citro2d */
	}
	g_look=0;
	if(!wanted){character_failed_look=-1;return true;}
	char path[48];
	snprintf(path,sizeof path,"romfs:/gfx/char_%d_%d.t3x",character,tunic);
	g_chars=C2D_SpriteSheetLoad(path);
	if(!g_chars){
		character_failed_look=wanted;character_retry_at=g_tick+120;
		return false;
	}
	g_look=wanted;character_failed_look=-1;
	return true;
}

static void sync_character(const Game *g)
{
	if(g->character*(MAX_TUNIC+1)+g->p.tunic!=g_look)load_character(g->character,g->p.tunic);
}
