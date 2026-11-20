/* Dialogue exported from the original prisoner script. */
static const char *const PRISONER_1[] = { "Hi, I'm Justin, the game's creator. Nintendo put me in jail because they don't like people making games using their assets.", "I hid many secrets in the rebel village. I hope you will find them all.", "It's dangerous to go alone, take this!" };
static const char *const PRISONER_2[] = { "They locked me up because they think I'm a witch. How absurd!", "Just because I have a black cat and I eat toad stew doesn't mean I'm a witch.", "Ok, I also own a magical broom, so I can see why they might think that.", "Ok fine, I'm a witch." };
static const char *const PRISONER_3[] = { "I am Error.", "Don't look into the death star, or you will die!", "All your base are belong to us!", "You have dysentery.", "Our princess is in another castle.", "What is a man? A miserable little pile of secrets." };
static const char *const PRISONER_4[] = { "Are you my lawyer? They said they would send for him. I don't think they will.", "I've been wrongfully accused. The justice system is corrupt in Hyrule." };
static const char *const PRISONER_5[] = { "They don't feed us enough here.", "I'm craving burgers and fries.", "I could use a glass of Lon-Lon milk." };
static const char *const PRISONER_6[] = { "Hi, I've been trying to reach you about your car's extended warranty." };
static const char *const PRISONER_7[] = { "What are you looking at?!", "Beat it kid!", "If these bars weren't here, I would sooo bump into you, causing your possessions to fly all over. Then I would take them." };
static const char *const PRISONER_8[] = { "I have 13 sons at home, I hope they are ok.", "Their names are Marky, Ricky, Danny, Terry, Mikey, Davey, Timmy, Tommy, Joey, Robby, Johnny, Brian, and Will." };
static const char *const PRISONER_9[] = { "The older you get, the better you were.", "Some days you are the pigeon, some days you are the statue. Today, bring an umbrella.", "A wise person never tries to get even. A wise person gets odder.", "Catch on fire with enthusiasm and people will come from miles to watch you burn.", "To truly find yourself you should play hide and seek alone.", "Two days from now, tomorrow will be yesterday.", "You will soon have an out-of-money experience.", "When working towards the solution of a problem, it always helps if you know the answer.", "Your inferiority complex is not good enough. Try harder.", "You are cleverly disguised as a responsible adult.", "You don't have to be faster than the bear, you just have to be faster than the slowest guy running from it.", "I see money in your future...it is not yours though.", "Hard work pays off in the future. Laziness pays off now.", "If at first you don't succeed, skydiving is not for you.", "If you think nobody cares you are alive, try missing a couple of car payments.", "The early bird gets the worm but the second mouse gets the cheese.", "He who laughs at himself never runs out of things to laugh at.", "The easiest way to find a lost object is to buy a replacement.", "The wise man is the one that makes you think he is dumb." };
static const char *const PRISONER_10[] = { "I used to live under a bridge.", "Hey, I remember you, didn't I give you a bottle once?", "Ya, that was my old pee bottle, I hope you were able to make use of it." };
static const char *const PRISONER_11[] = { "...\\\\\\Looks like she's dead..." };
static const char *const PRISONER_12[] = { "...\\\\\\Looks like she's dead..." };
static const char *const PRISONER_13[] = { "...\\\\\\Looks like he's dead..." };
_Static_assert(sizeof PRISONER_9 / sizeof *PRISONER_9 == PRISONER_FORTUNE_COUNT, "fortune count");
static const struct { const char *const *lines; unsigned count; } PRISONER_DIALOGUE[14] = {
	[1] = { PRISONER_1, sizeof PRISONER_1 / sizeof *PRISONER_1 },
	[2] = { PRISONER_2, sizeof PRISONER_2 / sizeof *PRISONER_2 },
	[3] = { PRISONER_3, sizeof PRISONER_3 / sizeof *PRISONER_3 },
	[4] = { PRISONER_4, sizeof PRISONER_4 / sizeof *PRISONER_4 },
	[5] = { PRISONER_5, sizeof PRISONER_5 / sizeof *PRISONER_5 },
	[6] = { PRISONER_6, sizeof PRISONER_6 / sizeof *PRISONER_6 },
	[7] = { PRISONER_7, sizeof PRISONER_7 / sizeof *PRISONER_7 },
	[8] = { PRISONER_8, sizeof PRISONER_8 / sizeof *PRISONER_8 },
	[9] = { PRISONER_9, sizeof PRISONER_9 / sizeof *PRISONER_9 },
	[10] = { PRISONER_10, sizeof PRISONER_10 / sizeof *PRISONER_10 },
	[11] = { PRISONER_11, sizeof PRISONER_11 / sizeof *PRISONER_11 },
	[12] = { PRISONER_12, sizeof PRISONER_12 / sizeof *PRISONER_12 },
	[13] = { PRISONER_13, sizeof PRISONER_13 / sizeof *PRISONER_13 },
};
