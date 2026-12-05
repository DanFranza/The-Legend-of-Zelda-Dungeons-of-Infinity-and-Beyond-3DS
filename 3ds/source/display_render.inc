/* Call display_prepare only outside C3D_FrameBegin/End. Deleting a linked
   target waits for the previous GPU queue (including its scanout callback),
   so change gfx mode only after deleting both old targets. libctru already
   reserves an 800x240 scanout buffer in every mode; no new scanout allocation
   is needed. A C2D target uses RGBA8 + DEPTH16: six bytes per pixel. */
typedef enum { DISPLAY_STANDARD, DISPLAY_HIRES, DISPLAY_STEREO } DisplayMode;
typedef struct {
	C3D_RenderTarget *top,*right;
	DisplayMode mode;
	bool hires_failed,stereo_failed;
} TopDisplay;

static void display_release(TopDisplay *d)
{
	if(d->right)C3D_RenderTargetDelete(d->right);
	if(d->top)C3D_RenderTargetDelete(d->top);
	d->top=d->right=NULL;
}

static void display_set_mode(DisplayMode mode)
{
	if(mode==DISPLAY_STEREO)gfxSet3D(true);
	else gfxSetWide(mode==DISPLAY_HIRES);
}

static bool display_prepare(TopDisplay *d,bool hires,bool stereo,bool supports_hires)
{
	/* A deliberate disable/enable permits another allocation attempt. Slider
	   movement and other frames otherwise keep a failed upgrade in 400px. */
	if(!hires)d->hires_failed=false;
	if(!stereo)d->stereo_failed=false;
	DisplayMode desired=stereo?(d->stereo_failed?DISPLAY_STANDARD:DISPLAY_STEREO):
	    hires && supports_hires && !d->hires_failed?DISPLAY_HIRES:DISPLAY_STANDARD;
	if(d->top && d->mode==desired)return true;
	display_release(d);
	if(desired!=DISPLAY_STANDARD &&
	   (linearSpaceFree()<4u*1024*1024 || vramSpaceFree()<240u*800*6+256u*1024)){
		if(desired==DISPLAY_HIRES)d->hires_failed=true;
		else d->stereo_failed=true;
		desired=DISPLAY_STANDARD;
	}
	display_set_mode(desired);
	d->top=C2D_CreateScreenTarget(GFX_TOP,GFX_LEFT);
	if(d->top && desired==DISPLAY_STEREO)d->right=C2D_CreateScreenTarget(GFX_TOP,GFX_RIGHT);
	if(!d->top || (desired==DISPLAY_STEREO && !d->right)){
		display_release(d);
		if(desired==DISPLAY_STANDARD){d->mode=DISPLAY_STANDARD;return false;}
		if(desired==DISPLAY_HIRES)d->hires_failed=true;
		else d->stereo_failed=true;
		desired=DISPLAY_STANDARD;display_set_mode(desired);
		d->top=C2D_CreateScreenTarget(GFX_TOP,GFX_LEFT);
	}
	d->mode=desired;
	return d->top!=NULL;
}
