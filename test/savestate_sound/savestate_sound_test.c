/* Plays a small program that keeps all four POKEY channels
 * changing, once straight through and once with a hidden frame
 * run and rolled back after every frame, as runahead does. Both
 * must produce the same samples, with either sound engine. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libretro.h>

#define FRAMES       120
#define MAX_SAMPLES  (FRAMES * 1024)
#define V4_SIZE      131361 /* the state without its sound section */

static const char *engine;
static const char *low_pass;
static int16_t *capture;
static size_t captured;
static int failures;
static int key_held;

static int16_t straight[MAX_SAMPLES];
static int16_t rolled[MAX_SAMPLES];
static uint8_t rom[0x4000];

static const uint8_t program[] = {
   0xA9, 0x03, 0x8D, 0x0F, 0xE8, /* lda #3    sta SKCTL */
   0xA9, 0xA8, 0x8D, 0x01, 0xE8, /* lda #$A8  sta AUDC1 */
   0xA9, 0x88, 0x8D, 0x03, 0xE8, /* lda #$88  sta AUDC2 */
   0xA9, 0x46, 0x8D, 0x05, 0xE8, /* lda #$46  sta AUDC3 */
   0xE6, 0x31,                   /* loop: inc $31       */
   0xD0, 0x02,                   /* bne +2              */
   0xE6, 0x30,                   /* inc $30             */
   0xA5, 0x30, 0x8D, 0x00, 0xE8, /* lda $30   sta AUDF1 */
   0x8D, 0x04, 0xE8,             /* sta AUDF3           */
   0xA5, 0x31, 0x8D, 0x02, 0xE8, /* lda $31   sta AUDF2 */
   0x29, 0x0F, 0x09, 0x10,       /* and #$0F  ora #$10  */
   0x8D, 0x07, 0xE8,             /* sta AUDC4 (volume only) */
   0x4C, 0x14, 0x80              /* jmp loop            */
};

static void check(int ok, const char *what)
{
   printf("%s  engine=%s low_pass=%s: %s\n", ok ? "ok  " : "FAIL",
         engine, low_pass, what);
   if (!ok)
      failures++;
}

static void log_quiet(enum retro_log_level level, const char *fmt, ...)
{
   (void)level;
   (void)fmt;
}

static bool environment(unsigned cmd, void *data)
{
   struct retro_variable *var;

   switch (cmd)
   {
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
         ((struct retro_log_callback*)data)->log = log_quiet;
         return true;
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
         return true;
      case RETRO_ENVIRONMENT_GET_VARIABLE:
         var = (struct retro_variable*)data;
         if (!strcmp(var->key, "a5200_enable_new_pokey"))
            var->value = engine;
         else if (!strcmp(var->key, "a5200_low_pass_filter"))
            var->value = low_pass;
         else if (!strcmp(var->key, "a5200_bios"))
            var->value = "internal";
         else
            return false;
         return true;
      default:
         break;
   }
   return false;
}

static void video(const void *data, unsigned width, unsigned height, size_t pitch)
{
   (void)data;
   (void)width;
   (void)height;
   (void)pitch;
}

static void sample(int16_t left, int16_t right)
{
   (void)left;
   (void)right;
}

static size_t sample_batch(const int16_t *data, size_t frames)
{
   size_t i;

   if (capture)
      for (i = 0; i < frames && captured < MAX_SAMPLES; i++)
         capture[captured++] = data[i * 2];
   return frames;
}

static void input_poll(void) { }

static int16_t input_state(unsigned port, unsigned device,
      unsigned index, unsigned id)
{
   (void)index;
   /* Keypad # and the 2nd fire button */
   return key_held && port == 0 && device == RETRO_DEVICE_JOYPAD &&
         (id == RETRO_DEVICE_ID_JOYPAD_X || id == RETRO_DEVICE_ID_JOYPAD_B);
}

static int start_core(void)
{
   struct retro_game_info game;

   memset(&game, 0, sizeof(game));
   game.path = "test.a52";
   game.data = rom;
   game.size = sizeof(rom);

   retro_set_environment(environment);
   retro_set_video_refresh(video);
   retro_set_audio_sample(sample);
   retro_set_audio_sample_batch(sample_batch);
   retro_set_input_poll(input_poll);
   retro_set_input_state(input_state);
   retro_init();
   capture = NULL;
   if (retro_load_game(&game))
      return 1;
   check(0, "content loads");
   retro_deinit();
   return 0;
}

/* A key pressed in a frame that is rolled back must still count
 * as newly pressed when that frame is run again */
static void run_input_test(void)
{
   uint8_t *state, *once, *again;
   size_t size;
   int i, same = 1;

   if (!start_core())
      return;
   size  = retro_serialize_size();
   state = (uint8_t*)calloc(1, size);
   once  = (uint8_t*)calloc(1, size);
   again = (uint8_t*)calloc(1, size);
   if (!state || !once || !again)
      exit(1);

   for (i = 0; i < 24; i++)
   {
      key_held = 0;
      retro_run();
      key_held = (i >> 2) & 1;
      retro_serialize(state, size);
      retro_run();
      retro_serialize(once, size);
      key_held = !key_held;
      retro_run();
      key_held = !key_held;
      retro_unserialize(state, size);
      retro_run();
      retro_serialize(again, size);
      if (memcmp(once, again, size))
         same = 0;
   }
   key_held = 0;
   check(same, "a frame run again sees the same key presses");

   free(state);
   free(once);
   free(again);
   retro_unload_game();
   retro_deinit();
}

/* The same content must run the same whatever ran before it */
static void run_restart_test(void)
{
   uint8_t *state[2];
   size_t size = 0;
   int i, j;

   for (i = 0; i < 2; i++)
   {
      if (!start_core())
         return;
      size     = retro_serialize_size();
      state[i] = (uint8_t*)calloc(1, size);
      if (!state[i])
         exit(1);
      for (j = 0; j < 9; j++)
         retro_run();
      retro_serialize(state[i], size);
      retro_unload_game();
      retro_deinit();
   }
   check(!memcmp(state[0], state[1], size), "a second start runs the same");
   free(state[0]);
   free(state[1]);
}

static void run_test(void)
{
   uint8_t *start, *frame, *again;
   size_t size, count, i;
   int varied = 0;

   if (!start_core())
      return;

   size  = retro_serialize_size();
   start = (uint8_t*)calloc(1, size);
   frame = (uint8_t*)calloc(1, size);
   again = (uint8_t*)malloc(size);
   if (!start || !frame || !again)
      exit(1);

   for (i = 0; i < 60; i++)
      retro_run();
   check(retro_serialize(start, size), "state saves");

   captured = 0;
   capture  = straight;
   for (i = 0; i < FRAMES; i++)
      retro_run();
   count = captured;
   for (i = 1; i < count; i++)
      if (straight[i] != straight[0])
         varied = 1;
   check(varied, "the program is audible");

   capture = NULL;
   check(retro_unserialize(start, size), "state loads");
   memset(again, 0, size);
   check(retro_serialize(again, size) && !memcmp(start, again, size),
         "a loaded state saves back as the same bytes");

   captured = 0;
   for (i = 0; i < FRAMES; i++)
   {
      capture = rolled;
      retro_run();
      capture = NULL;
      retro_serialize(frame, size);
      retro_run();
      retro_unserialize(frame, size);
   }
   check(captured == count &&
         !memcmp(straight, rolled, count * sizeof(straight[0])),
         "rolled back frames leave the sound as it was");

   /* States from before the sound section */
   memset(start + V4_SIZE, 0, size - V4_SIZE);
   check(retro_unserialize(start, size), "a state without sound loads");

   /* Hostile sound state: must load or fail, not fault */
   retro_serialize(frame, size);
   memset(frame + V4_SIZE + 9, 0x7F, 16000);
   retro_unserialize(frame, size);
   for (i = 0; i < 10; i++)
      retro_run();
   check(1, "a damaged sound section is harmless");

   free(start);
   free(frame);
   free(again);
   retro_unload_game();
   retro_deinit();
}

int main(void)
{
   static const char *const toggle[2] = { "enabled", "disabled" };
   int i;

   memset(rom, 0xEA, sizeof(rom));
   memcpy(rom, program, sizeof(program));
   rom[0x3FFD] = 0xFF; /* no title screen */
   rom[0x3FFE] = 0x00;
   rom[0x3FFF] = 0x80;

   for (i = 0; i < 4; i++)
   {
      engine   = toggle[i & 1];
      low_pass = toggle[i >> 1];
      run_restart_test();
      run_input_test();
      run_test();
   }

   printf("savestate_sound_test: %s\n", failures ? "FAILED" : "passed");
   return failures ? 1 : 0;
}
