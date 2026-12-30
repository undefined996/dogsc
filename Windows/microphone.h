// Optional default microphone, 48 kHz stereo PCM -> AAC.
// The UI thread drains completed buffers in submission order.
#include <mmsystem.h>
#define BLOCKS 16
#define BLOCK_BYTES 19200
static HWAVEIN mic;
static DWORD audioStream;
static WAVEHDR headers[BLOCKS];
static BYTE pcm[BLOCKS][BLOCK_BYTES];
static unsigned head;
static LONGLONG audioBytes;

static HRESULT audioType(BOOL output){
    IMFMediaType *type=NULL;
    HRESULT hr;
    TRY(MFCreateMediaType(&type));
    TRY(IMFMediaType_SetGUID(type,&MF_MT_MAJOR_TYPE,&MFMediaType_Audio));
    TRY(IMFMediaType_SetGUID(type,&MF_MT_SUBTYPE,output?&MFAudioFormat_AAC:&MFAudioFormat_PCM));
    TRY(IMFMediaType_SetUINT32(type,&MF_MT_AUDIO_NUM_CHANNELS,2));
    TRY(IMFMediaType_SetUINT32(type,&MF_MT_AUDIO_SAMPLES_PER_SECOND,48000));
    TRY(IMFMediaType_SetUINT32(type,&MF_MT_AUDIO_BITS_PER_SAMPLE,16));
    TRY(IMFMediaType_SetUINT32(type,&MF_MT_AUDIO_AVG_BYTES_PER_SECOND,output?20000:192000));
    if(output){
        TRY(IMFSinkWriter_AddStream(writer,type,&audioStream));
    }else{
        TRY(IMFMediaType_SetUINT32(type,&MF_MT_AUDIO_BLOCK_ALIGNMENT,4));
        TRY(IMFSinkWriter_SetInputMediaType(writer,audioStream,type,NULL));
    }
done:
    if(type)IMFMediaType_Release(type);
    return hr;
}

static HRESULT openMic(void){
    WAVEFORMATEX fmt={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
    head=0;audioBytes=0;
    memset(headers,0,sizeof(headers));
    if(waveInOpen(&mic,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL))return E_FAIL;
    for(int i=0;i<BLOCKS;i++){
        WAVEHDR *b=headers+i;
        b->lpData=(LPSTR)pcm[i];
        b->dwBufferLength=BLOCK_BYTES;
        if(waveInPrepareHeader(mic,b,sizeof(*b))||waveInAddBuffer(mic,b,sizeof(*b)))return E_FAIL;
    }
    return S_OK;
}

static HRESULT drainMic(BOOL stopping){
    HRESULT hr=S_OK;
    IMFMediaBuffer *buffer=NULL;
    IMFSample *sample=NULL;
    for(int i=0;mic && i<BLOCKS;i++){
        WAVEHDR *b=&headers[head];
        if(!(b->dwFlags&WHDR_DONE))break;
        DWORD size=b->dwBytesRecorded;
        if(size){
            BYTE *dest;
            TRY(MFCreateMemoryBuffer(size,&buffer));
            TRY(IMFMediaBuffer_Lock(buffer,&dest,NULL,NULL));
            memcpy(dest,b->lpData,size);
            TRY(IMFMediaBuffer_Unlock(buffer));
            TRY(IMFMediaBuffer_SetCurrentLength(buffer,size));
            TRY(MFCreateSample(&sample));
            TRY(IMFSample_AddBuffer(sample,buffer));
            TRY(IMFSample_SetSampleTime(sample,audioBytes*10000000/192000));
            TRY(IMFSample_SetSampleDuration(sample,(LONGLONG)size*10000000/192000));
            TRY(IMFSinkWriter_WriteSample(writer,audioStream,sample));
            audioBytes+=size;
            IMFSample_Release(sample);sample=NULL;
            IMFMediaBuffer_Release(buffer);buffer=NULL;
        }
        head=(head+1)%BLOCKS;
        if(!stopping && waveInAddBuffer(mic,b,sizeof(*b)))return E_FAIL;
    }
done:
    if(sample)IMFSample_Release(sample);
    if(buffer)IMFMediaBuffer_Release(buffer);
    return hr;
}

static HRESULT closeMic(void){
    if(!mic)return S_OK;
    waveInReset(mic);
    HRESULT hr=active?drainMic(TRUE):S_OK;
    for(int i=0;i<BLOCKS;i++)
        if(headers[i].dwFlags&WHDR_PREPARED)waveInUnprepareHeader(mic,headers+i,sizeof(WAVEHDR));
    waveInClose(mic);mic=NULL;
    return hr;
}
