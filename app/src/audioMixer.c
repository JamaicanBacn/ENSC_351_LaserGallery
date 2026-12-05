// Incomplete implementation of an audio mixer. Search for "REVISIT" to find things
// which are left as incomplete.
// Note: Generates low latency audio on BeagleBone Black; higher latency found on host.
#include "audioMixer.h"
#include <alsa/asoundlib.h>
#include <stdbool.h>
#include <pthread.h>
#include <stdatomic.h>
#include <limits.h>
#include <string.h>
#include <time.h>


static snd_pcm_t *handle;

#define DEFAULT_VOLUME 100

#define SAMPLE_RATE 44100
#define NUM_CHANNELS 1
#define SAMPLE_SIZE (sizeof(short)) 			// bytes per sample
// Sample size note: This works for mono files because each sample ("frame') is 1 value.
// If using stereo files then a frame would be two samples.

static unsigned long playbackBufferSize = 0;
static short *playbackBuffer = NULL;


// Currently active (waiting to be played) sound bites
#define MAX_SOUND_BITES 30
typedef struct {
	// A pointer to a previously allocated sound bite (wavedata_t struct).
	// Note that many different sound-bite slots could share the same pointer
	// (overlapping cymbal crashes, for example)
	wavedata_t *pSound;

	// The offset into the pData of pSound. Indicates how much of the
	// sound has already been played (and hence where to start playing next).
	int location;
} playbackSound_t;
static playbackSound_t soundBites[MAX_SOUND_BITES];

// Playback threading
void* playbackThread(void* arg);
static atomic_bool stopping = false;
static pthread_t playbackThreadId;
static pthread_mutex_t audioMutex = PTHREAD_MUTEX_INITIALIZER;

static pthread_mutex_t volumeMutex = PTHREAD_MUTEX_INITIALIZER;
static int volume = 0;
static snd_mixer_t *volumeMixer;
static snd_mixer_elem_t *volumeControl;
static long volumeMin, volumeMax;

static void initVolumeMixer(void)
{
    snd_mixer_t *mixer;
    if (snd_mixer_open(&mixer, 0) < 0) {
        return;
    }

    if (snd_mixer_attach(mixer, "default") >= 0 &&
        snd_mixer_selem_register(mixer, NULL, NULL) >= 0 &&
        snd_mixer_load(mixer) >= 0) {
        const char *preferred[] = {"Speaker", "Headphone", "PCM", "Master"};
        size_t bestRank = sizeof preferred / sizeof preferred[0] + 1;
        for (snd_mixer_elem_t *elem = snd_mixer_first_elem(mixer); elem;
             elem = snd_mixer_elem_next(elem)) {
            if (!snd_mixer_selem_is_active(elem) ||
                !snd_mixer_selem_has_playback_volume(elem)) {
                continue;
            }
            size_t rank = 0;
            const char *name = snd_mixer_selem_get_name(elem);
            while (rank < sizeof preferred / sizeof preferred[0] &&
                   strcmp(name, preferred[rank]) != 0) {
                ++rank;
            }
            long min, max;
            if (rank < bestRank &&
                snd_mixer_selem_get_playback_volume_range(elem, &min, &max) >= 0 &&
                max > min) {
                volumeControl = elem;
                volumeMin = min;
                volumeMax = max;
                bestRank = rank;
            }
        }
    }

    if (volumeControl) {
        volumeMixer = mixer;
    } else {
        snd_mixer_close(mixer);
    }
}

void AudioMixer_init(void)
{
    initVolumeMixer();
    if (!volumeControl) {
        fprintf(stderr, "Using software volume for game audio (no ALSA playback volume control).\n");
    }
    AudioMixer_setVolume(DEFAULT_VOLUME);

	// Initialize the currently active sound-bites being played
	// REVISIT:- Implement this. Hint: set the pSound pointer to NULL for each
	//     sound bite.




	// Open the PCM output
	int err = snd_pcm_open(&handle, "default", SND_PCM_STREAM_PLAYBACK, 0);
	if (err < 0) {
		fprintf(stderr, "Playback open error: %s\n", snd_strerror(err));
		exit(EXIT_FAILURE);
	}

	// Configure parameters of PCM output
	err = snd_pcm_set_params(handle,
			SND_PCM_FORMAT_S16_LE,
			SND_PCM_ACCESS_RW_INTERLEAVED,
			NUM_CHANNELS,
			SAMPLE_RATE,
			1,			// Allow software resampling
			50000);		// 0.05 seconds per buffer
	if (err < 0) {
		fprintf(stderr, "Playback open error: %s\n", snd_strerror(err));
		exit(EXIT_FAILURE);
	}

	// Allocate this software's playback buffer to be the same size as the
	// the hardware's playback buffers for efficient data transfers.
	// ..get info on the hardware buffers:
 	unsigned long unusedBufferSize = 0;
	snd_pcm_get_params(handle, &unusedBufferSize, &playbackBufferSize);
	// ..allocate playback buffer:
	playbackBuffer = malloc(playbackBufferSize * sizeof(*playbackBuffer));

	// Launch playback thread:
	int thread_err = pthread_create(&playbackThreadId, NULL, playbackThread, NULL);

	if( thread_err != 0)
	{
		perror("AUDIO PLAYBACK THREAD CREATE FAILED");
		exit(1);
	}
}


// Client code must call AudioMixer_freeWaveFileData to free dynamically allocated data.
void AudioMixer_readWaveFileIntoMemory(char *fileName, wavedata_t *pSound)
{
	assert(pSound);

	// The PCM data in a wave file starts after the header:
	const int PCM_DATA_OFFSET = 44;

	// Open the wave file
	FILE *file = fopen(fileName, "r");
	if (file == NULL) {
		fprintf(stderr, "ERROR: Unable to open file %s.\n", fileName);
		exit(EXIT_FAILURE);
	}

	// Get file size
	fseek(file, 0, SEEK_END);
	int sizeInBytes = ftell(file) - PCM_DATA_OFFSET;
	pSound->numSamples = sizeInBytes / SAMPLE_SIZE;

	// Search to the start of the data in the file
	fseek(file, PCM_DATA_OFFSET, SEEK_SET);

	// Allocate space to hold all PCM data
	pSound->pData = malloc(sizeInBytes);
	if (pSound->pData == 0) {
		fprintf(stderr, "ERROR: Unable to allocate %d bytes for file %s.\n",
				sizeInBytes, fileName);
		exit(EXIT_FAILURE);
	}

	// Read PCM data from wave file into memory
	int samplesRead = fread(pSound->pData, SAMPLE_SIZE, pSound->numSamples, file);
	fclose(file);
	if (samplesRead != pSound->numSamples) {
		fprintf(stderr, "ERROR: Unable to read %d samples from file %s (read %d).\n",
				pSound->numSamples, fileName, samplesRead);
		exit(EXIT_FAILURE);
	}
}

void AudioMixer_freeWaveFileData(wavedata_t *pSound)
{
	pSound->numSamples = 0;
	free(pSound->pData);
	pSound->pData = NULL;
}

void AudioMixer_queueSound(wavedata_t *pSound)
{
	// Ensure we are only being asked to play "good" sounds:
	assert(pSound->numSamples > 0);
	assert(pSound->pData);

	// Insert the sound by searching for an empty sound bite spot
	/*
	 * REVISIT: Implement this:
	 * 1. Since this may be called by other threads, and there is a thread
	 *    processing the soundBites[] array, we must ensure access is threadsafe.
	 * 2. Search through the soundBites[] array looking for a free slot.
	 * 3. If a free slot is found, place the new sound file into that slot.
	 *    Note: You are only copying a pointer, not the entire data of the wave file!
	 * 4. After searching through all slots, if no free slot is found then print
	 *    an error message to the console (and likely just return vs asserting/exiting
	 *    because the application most likely doesn't want to crash just for
	 *    not being able to play another wave file.
	 */

	 pthread_mutex_lock(&audioMutex);

	for(int i = 0; i < MAX_SOUND_BITES ; i++)
	{

		if( soundBites[i].pSound == NULL)
		{
			
			soundBites[i].pSound = pSound;
			soundBites[i].location = 0;
			pthread_mutex_unlock(&audioMutex);
			return;
			
		}
	}

	pthread_mutex_unlock(&audioMutex);
	return;






}

void AudioMixer_playExclusive(wavedata_t *pSound)
{
    assert(pSound && pSound->numSamples > 0 && pSound->pData);
    pthread_mutex_lock(&audioMutex);
    memset(soundBites, 0, sizeof(soundBites));
    soundBites[0].pSound = pSound;
    pthread_mutex_unlock(&audioMutex);
}

void AudioMixer_cleanup(void)
{


	// Stop the PCM generation thread
	stopping = true;
	pthread_join(playbackThreadId, NULL);

	// Shutdown the PCM output, allowing any pending sound to play out (drain)
	snd_pcm_drain(handle);
	snd_pcm_close(handle);
    if (volumeMixer) {
        snd_mixer_close(volumeMixer);
        volumeMixer = NULL;
        volumeControl = NULL;
    }

	// Free playback buffer
	// (note that any wave files read into wavedata_t records must be freed
	//  in addition to this by calling AudioMixer_freeWaveFileData() on that struct.)
	free(playbackBuffer);
	playbackBuffer = NULL;


	fflush(stdout);
}


int AudioMixer_getVolume()
{
	// Return the cached volume; good enough unless someone is changing
	// the volume through other means and the cached value is out of date.
	pthread_mutex_lock(&volumeMutex);
	int current = volume;
	pthread_mutex_unlock(&volumeMutex);
	return current;
}

static void setVolumeLocked(int newVolume)
{
    if (newVolume < 0 || newVolume > AUDIOMIXER_MAX_VOLUME) {
        fprintf(stderr, "ERROR: Volume must be between 0 and 100.\n");
        return;
    }

    if (volumeControl) {
        long level = volumeMin + (volumeMax - volumeMin) * newVolume / AUDIOMIXER_MAX_VOLUME;
        int result = snd_mixer_selem_set_playback_volume_all(volumeControl, level);
        if (result < 0) {
            fprintf(stderr, "ALSA volume: %s\n", snd_strerror(result));
            return;
        }
    }
    volume = newVolume;
}

void AudioMixer_setVolume(int value)
{
    pthread_mutex_lock(&volumeMutex);
    setVolumeLocked(value);
    pthread_mutex_unlock(&volumeMutex);
}

void AudioMixer_adjustVolume(int delta)
{
    pthread_mutex_lock(&volumeMutex);
    int value = volume + delta;
    if (value < 0) value = 0;
    if (value > AUDIOMIXER_MAX_VOLUME) value = AUDIOMIXER_MAX_VOLUME;
    if (value != volume) setVolumeLocked(value);
    pthread_mutex_unlock(&volumeMutex);
}

// Read the persisted per-sound gains on the playback thread so changes apply live.
static int soundGains[6] = {100, 100, 100, 100, 100, 100};
static void refreshSoundGains(void)
{
    static time_t lastSecond;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0 || now.tv_sec == lastSecond) return;
    lastSecond = now.tv_sec;
    FILE *file = fopen("sound-volumes.txt", "r");
    if (!file) return;
    int values[6];
    int count = fscanf(file, "%d %d %d %d %d %d", &values[0], &values[1], &values[2], &values[3], &values[4], &values[5]);
    fclose(file);
    if (count != 6) return;
    for (int i = 0; i < 6; ++i) if (values[i] < 0 || values[i] > 100) return;
    memcpy(soundGains, values, sizeof soundGains);
}

// Fill the buff array with new PCM values to output.
//    buff: buffer to fill with new PCM data from sound bites.
//    size: the number of *values* to store into buff
static void fillPlaybackBuffer(short *buff, int size)
{
	/*
	 * REVISIT: Implement this
	 * 1. Wipe the buff to all 0's to clear any previous PCM data.
	 *    Hint: use memset(); read the docs about its use of size.
	 * 2. Since this is called from a background thread, and soundBites[] array
	 *    may be used by any other thread, must synchronize this.
	 * 3. Loop through each slot in soundBites[], which are sounds that are either
	 *    waiting to be played, or partially already played:
	 *    - If the sound bite slot is unused, do nothing for this slot.
	 *    - Otherwise "add" this sound bite's data to the play-back buffer
	 *      (other sound bites needing to be played back will also add to the same data).
	 *      * Record that this portion of the sound bite has been played back by incrementing
	 *        the location inside the data where play-back currently is.
	 *      * If you have now played back the entire sample, free the slot in the
	 *        soundBites[] array.
	 *
	 * Notes on "adding" PCM samples:
	 * - PCM is stored as signed shorts (between SHRT_MIN and SHRT_MAX).
	 * - When adding values, ensure there is not an overflow. Any values which would
	 *   greater than SHRT_MAX should be clipped to SHRT_MAX; likewise for underflow.
	 * - Don't overflow any arrays!
	 * - Efficiency matters here! The compiler may do quite a bit for you, but it doesn't
	 *   hurt to keep it in mind. Here are some tips for efficiency and readability:
	 *   * If, for each pass of the loop which "adds" you need to change a value inside
	 *     a struct inside an array, it may be faster to first load the value into a local
	 *      variable, increment this variable as needed throughout the loop, and then write it
	 *     back into the struct inside the array after. For example:
	 *           int offset = myArray[someIdx].value;
	 *           for (int i =...; i < ...; i++) {
	 *               offset ++;
	 *           }
	 *           myArray[someIdx].value = offset;
	 *   * If you need a value in a number of places, try loading it into a local variable
	 *          int someNum = myArray[someIdx].value;
	 *          if (someNum < X || someNum > Y || someNum != Z) {
	 *              someNum = 42;
	 *          }
	 *          ... use someNum vs myArray[someIdx].value;
	 *
	 */

	pthread_mutex_lock(&audioMutex);
	
	memset( buff , 0 , size * sizeof(short));

	

	for( int i = 0; i < MAX_SOUND_BITES; i++)
	{
		playbackSound_t* current_sound = &soundBites[i];
		int location = current_sound->location;

		wavedata_t* pSound = current_sound->pSound;
		
		if( pSound == NULL) continue;

		int samples = pSound->numSamples;
        int gain = pSound->volumeIndex >= 0 && pSound->volumeIndex < 6 ? soundGains[pSound->volumeIndex] : 100;

		for(int j = 0; j < size && location < samples; j++ )
		{

			

			int PCM = buff[j] + pSound->pData[location] * gain / 100;

			if( PCM >= SHRT_MAX )
			{
				buff[j] = SHRT_MAX;
			}
			else if( PCM <= SHRT_MIN )
			{
				buff[j] = SHRT_MIN;
			}
			else{

			buff[j] = PCM;
			}

			location++;
			
		}

		if( location == samples )
		{
			current_sound->pSound = NULL;
			current_sound->location = 0;
		}
		else
		{
			current_sound->location = location;
		}
	}

	pthread_mutex_unlock(&audioMutex);


}


void* playbackThread(void* _arg)
{
	(void*)_arg;

	while (!stopping) {
		// Generate next block of audio
        refreshSoundGains();
        fillPlaybackBuffer(playbackBuffer, playbackBufferSize);
        if (!volumeControl) {
            int gain = AudioMixer_getVolume();
            for (unsigned long i = 0; i < playbackBufferSize; ++i) {
                playbackBuffer[i] = playbackBuffer[i] * gain / AUDIOMIXER_MAX_VOLUME;
            }
        }

		// Output the audio
		snd_pcm_sframes_t frames = snd_pcm_writei(handle,
				playbackBuffer, playbackBufferSize);

		// Check for (and handle) possible error conditions on output
		if (frames < 0) {
			frames = snd_pcm_recover(handle, frames, 1);
		}
		if (frames < 0) {
			fprintf(stderr, "ERROR: Failed writing audio with snd_pcm_writei(): %li\n",
					frames);
			exit(EXIT_FAILURE);
		}
		if (frames > 0 && frames < playbackBufferSize) {
			fprintf(stderr, "Short write (expected %li, wrote %li)\n",
					playbackBufferSize, frames);
		}
	}

	return NULL;
}