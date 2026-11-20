#ifndef AUDIO_H
#define AUDIO_H

enum { MUS_NONE = -1, MUS_TITLE, MUS_DUNGEON1, MUS_DUNGEON2, MUS_DUNGEON3, MUS_BOSS, MUS_BOSS_DEFEATED, MUS_CLAW, MUS_CLAW_MOTOR,
	MUS_TITLE_INTRO, MUS_MENU, MUS_START_INTRO, MUS_START, MUS_CASTLE_INTRO, MUS_CASTLE, MUS_MINES, MUS_RAIN,
	MUS_CAVE_INTRO, MUS_CAVE, MUS_BOSS_INTRO, MUS_HALLWAY, MUS_FINAL_INTRO, MUS_FINAL, MUS_CREDITS, MUS_WATERFALL, MUS_CRYSTALS, MUS_ENDING, MUS_COUNT };

/* How the audio stands, shown in Options: the console stays silent without DSP firmware (dspfirm.cdc), and without the pack it has synthesised effects only. */
typedef enum { AUDIO_OFF, AUDIO_OK, AUDIO_NO_DSP, AUDIO_NO_PACK, AUDIO_BAD_PACK } AudioStatus;
AudioStatus audio_status(void);
/* The track played before `track` loops, MUS_NONE when it starts straight away. */
int audio_intro_of(int track);

/* Starts ndsp and loads the effects from romfs:/audio.bin (the game's own sounds), falling back to
   synthesised ones; the game stays silent when ndsp fails (for example without DSP firmware). */
void audio_init(void);
void audio_play(int sfx);
/* Loops `track` after its intro, if it has one (MUS_BOSS_DEFEATED plays once); MUS_NONE stops the music. Selecting the track already playing does nothing. */
void audio_music(int track);
/* Scales the music channel, 1 being the Options volume: the title music fades out under the credits. Selecting another track keeps it. */
void audio_music_gain(float gain);
/* Loops a sound, here MUS_CLAW_MOTOR, on a channel of its own beside the music at the effects volume. MUS_NONE stops it and
   keeps its samples for the next start; audio_loop_release() frees them. */
void audio_loop(int track);
void audio_loop_release(void);
/* Scales the looped sound, 1 being the effects volume: the rain runs at a third of it. Kept across tracks, so set it with the track. */
void audio_loop_gain(float gain);
/* Volumes from 0 to 10. */
void audio_set_volume(int sfx, int music);
void audio_exit(void);

#endif
