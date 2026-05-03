# Game 1 Sound Editing Guide

All Game 1 sound effects are defined in:

```text
game_1/Game1Sound.c
```

## 1. Available sound effects

`Game1Sound.c` contains four sound sequences:

- `g_intro_seq`: opening subtitle sound
- `g_coin_seq`: coin collection sound
- `g_win_seq`: victory sound
- `g_lose_seq`: death/failure sound

Each row has the following format:

```c
{ frequency_hz, duration_ms, volume_percent }
```

Example:

```c
{ NOTE_C5, 140, 34 }
```

This means:

- play note C5
- keep it for 140 ms
- use 34% of the local sound volume

## 2. Changing pitch

### Method A: Use another note name

`Buzzer.h` already defines many note names, for example:

```c
NOTE_C5
NOTE_E5
NOTE_G5
NOTE_C6
```

Changing a step to a higher note makes the sound sharper. Changing it to a lower note makes the sound deeper.

Example: make the coin sound higher:

```c
static const Game1SoundStep g_coin_seq[] = {
    {NOTE_A6, 50, 35},
    {NOTE_E7, 80, 40}
};
```

### Method B: Use a raw frequency

You can also use a number directly:

```c
{1200, 80, 30}
```

This means 1200 Hz, 80 ms, and 30% volume.

## 3. Changing rhythm

Change the second number, `duration_ms`.

For example:

```c
{NOTE_C5, 80, 34}
```

is much shorter than:

```c
{NOTE_C5, 300, 34}
```

## 4. Changing loudness

Change the third number, `volume`.

Suggested range:

- 20-30: quiet
- 30-40: suitable for normal use
- above 50: louder and possibly harsh

Example:

```c
{NOTE_C5, 140, 50}
```

is louder than:

```c
{NOTE_C5, 140, 25}
```

## 5. Adding a pause

Set the frequency to `0`:

```c
{0, 80, 0}
```

This means 80 ms of silence.

## 6. Trigger points

The sound effects are triggered in these places:

- opening subtitle: `ShowStoryScreen()` calls `Game1Sound_PlayIntro()`
- coin collection: `CheckCoinCollection()` calls `Game1Sound_PlayCoin()`
- victory: the result screen calls `Game1Sound_PlayWin()`
- death/failure: the result screen calls `Game1Sound_PlayLose()`

## 7. After editing

After changing `Game1Sound.c`, rebuild the project and download it to the board.

## Potentiometer master volume on PC4

This version supports real-time buzzer volume control through a potentiometer connected to **PC4**.

Wiring:

- potentiometer wiper/middle pin -> `PC4`
- two side pins -> `3.3V` and `GND`
- `BT3` remains on `PC3` and is not affected

Implementation files:

```text
game_1/PotVolume.c
game_1/PotVolume.h
game_1/Game1Sound.c
```

During sound updates, the program periodically reads the potentiometer and maps the ADC value to a 0-100% master-volume value. This master volume is then multiplied by each sound step's local `volume`.

To change the volume response speed, edit this part in `Game1Sound.c`:

```c
if ((uint32_t)(now - g_last_pot_tick) >= 50U) {
```

Decrease `50U` for a faster response. Increase it for a smoother and more stable response.
