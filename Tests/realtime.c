/* For window.sh on a machine without a sound card: makes ALSA's null device take as long as a real one. gcc -shared -fPIC -o realtime.so realtime.c -ldl */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <time.h>
#include <alsa/asoundlib.h>
static double at;static void pace(double n){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);double now=t.tv_sec+t.tv_nsec*1e-9;if(at<now-.1)at=now;at+=n/44100;double w=at-now;if(w>0){struct timespec s={(time_t)w,(long)((w-(time_t)w)*1e9)};nanosleep(&s,0);}}
snd_pcm_sframes_t snd_pcm_writei(snd_pcm_t*h,const void*b,snd_pcm_uframes_t n){static snd_pcm_sframes_t(*f)(snd_pcm_t*,const void*,snd_pcm_uframes_t);if(!f)f=dlsym(RTLD_NEXT,"snd_pcm_writei");pace(n);return f(h,b,n);}
snd_pcm_sframes_t snd_pcm_writen(snd_pcm_t*h,void**b,snd_pcm_uframes_t n){static snd_pcm_sframes_t(*f)(snd_pcm_t*,void**,snd_pcm_uframes_t);if(!f)f=dlsym(RTLD_NEXT,"snd_pcm_writen");pace(n);return f(h,b,n);}
