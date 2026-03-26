#include "sample_common.h"
#include "speech_recognizer.h"

int ESRIns(AIKIT_ParamBuilder *paramBuilder, const char* audio_path, int fsa_count, long* readLen)
{
    int ret = 0;
    long fileSize = 0;
    long curLen = 0;
    char data[320] = {0};
    FILE *file = nullptr;
    int *index = (int *)malloc(fsa_count * sizeof(int));

    AIKIT_DataStatus status = AIKIT_DataBegin;
    AIKIT_DataBuilder *dataBuilder = AIKIT_DataBuilder::create();
    
    AIKIT_HANDLE *handle = nullptr;
    AiAudio* aiAudio_raw = nullptr;

    for (int i = 0; i < fsa_count;++i)
    {
        index[i] = i;
    }
    ret = AIKIT_SpecifyDataSet("e75f07b62", "FSA", index, fsa_count);
    free(index);
    if (ret != 0)
    {
        printf("AIKIT_SpecifyDataSet failed:%d\n", ret);
        goto exit;
    }

    ret = AIKIT_Start(ESR_ABILITY, AIKIT_Builder::build(paramBuilder), nullptr, &handle);
    if (ret != 0)
    {
        printf("AIKIT_Start failed:%d\n", ret);
        goto exit;
    }

    file = fopen(audio_path, "rb");
    if (file == nullptr)
    {
        printf("fopen failed\n");
        goto exit;
    }
    //注意，如果写入音频是wav，请去掉wav的头 44字节
    fseek(file, 0, SEEK_END);
    fileSize = ftell(file);
    fseek(file, *readLen, SEEK_SET);
    //wav文件
    //fseek(file, 44, SEEK_SET);

    dataBuilder = AIKIT_DataBuilder::create();
    while (fileSize > *readLen)
    {
        //printf("redlen: %ld\n", *readLen);
        curLen = fread(data, 1, sizeof(data), file);
        *readLen += curLen;
        dataBuilder->clear();
        if (*readLen == 320)
            status = AIKIT_DataBegin;
        else
            status = AIKIT_DataContinue;
        
        aiAudio_raw = AiAudio::get("audio")->data(data,curLen)->status(status)->valid();
        dataBuilder->payload(aiAudio_raw);

        ret = ESRGetRlt(handle, dataBuilder);
        if(ret != 0)
            goto exit;
    }

    *readLen = -1;
    dataBuilder->clear();
    status = AIKIT_DataEnd;
    aiAudio_raw = AiAudio::get("audio")->data(data, 0)->status(status)->valid();
    dataBuilder->payload(aiAudio_raw);

    ret = ESRGetRlt(handle, dataBuilder);
    if (ret != 0)
        goto exit;

    ret = AIKIT_End(handle);
    if (ret != 0)
    {
        printf("AIKIT_End failed : %d\n", ret);
    }
    

exit:
    if(handle != nullptr)
        AIKIT_End(handle);
    if(dataBuilder != nullptr){
        delete dataBuilder;
        dataBuilder = nullptr;
    }
    if (file != nullptr)
    {
        fclose(file);
    }

    return ret;
}

void esr_mic(int fsa_count)
{
    int ret = 0;
    struct speech_rec esr;

    ret = sr_init(&esr, fsa_count, ESR_ABILITY, SR_MIC);
    if (ret)
    {
        printf("speech recognizer init failed\n");
		return;
    }
    ret = sr_start_listening(&esr);
	if (ret) {
		printf("start listen failed %d\n", ret);
	}
    pthread_join(esr.recorder->rec_thread, NULL);
    // while(i++ < 15)
    // 	sleep(1);
    ret = sr_stop_listening(&esr);
	if (ret) {
		printf("stop listening failed %d\n", ret);
	}

	sr_uninit(&esr);
}

void TestESR(const AIKIT_Callbacks& cbs)
{
    int ret = 0;
    AIKIT_ParamBuilder *engineParam = AIKIT_ParamBuilder::create();
    AIKIT_CustomBuilder *customBuilder = AIKIT_CustomBuilder::create();
    AIKIT_ParamBuilder *paramBuilder = nullptr;
    int aud_src = 0;
    
    FILE *file_list = NULL;
    char key_file[100];

    printf("======================= ESR Start ===========================\n");
    AIKIT_RegisterAbilityCallback(ESR_ABILITY, cbs);
 
    engineParam->clear();
    engineParam->param("decNetType","fsa",strlen("fsa"));
    engineParam->param("punishCoefficient",0.0);
    // 0 中文 1英文
    engineParam->param("wfst_addType",0);
    ret = AIKIT_EngineInit(ESR_ABILITY, engineParam->build());
    if (ret != 0)
    {
        printf("AIKIT_EngineInit failed:%d\n", ret);
        goto exit;
    }

    customBuilder->clear();
    // 插词
    customBuilder->textPath("FSA", "./resource/esr/fsa/cn_fsa.txt", 0);
    customBuilder->textPath("FSA", "./resource/esr/fsa/en_fsa.txt", 1);

    ret = AIKIT_LoadData(ESR_ABILITY, AIKIT_Builder::build(customBuilder));
    if (ret != 0)
    {
        printf("AIKIT_LoadData failed:%d\n", ret);
        goto exit;
    }

    printf("=================================\n");
    printf("  Where the audio comes from?\n"
           "  0: From a audio file.\n  1: From microphone.\n");
    printf("=================================\n");
	// scanf("%d", &aud_src);
	if(aud_src != 0) {
		printf("Demo recognizing the speech from microphone\n");
		printf("record start!\n");

		esr_mic(2);

		printf("record end\n");
	} else {
		printf("Demo recgonizing the speech from recorded audio files\n");
        paramBuilder = AIKIT_ParamBuilder::create();
        paramBuilder->clear();
        paramBuilder->param("languageType", 0);        // 0 中文 1英文
        paramBuilder->param("vadEndGap", 75);          // vad子句之间的间隔时间,单位为10ms
        paramBuilder->param("vadOn", true);            // 是否开启vad
        paramBuilder->param("beamThreshold", 20);      // 解码门限
        paramBuilder->param("hisGramThreshold", 3000); // 解码活动弧的数量限制
        paramBuilder->param("postprocOn", false);      // 后处理开关限制
        paramBuilder->param("vadResponsetime", 1000);
        paramBuilder->param("vadLinkOn", true);
        paramBuilder->param("vadSpeechEnd", 100); // 单位为10ms，80为800ms，0.8s
        int loop = 1;

        while(loop--)
        {
            long readLen = 0;
            while (readLen >= 0)
            {
                ret = ESRIns(paramBuilder, "./resource/esr/testAudio/cn_test.pcm", 2, &readLen);
                if (ret != 0 && ret != ESR_RESULT_END)
                    goto exit;
            }
        }
        
    }
    
exit:
    if(customBuilder != nullptr){
        delete customBuilder;
        customBuilder = nullptr;
    }
    if(paramBuilder != nullptr){
        delete paramBuilder;
        paramBuilder = nullptr;
    }
    if(file_list != NULL)
    {
        fclose(file_list);
        file_list = NULL;
    }

    AIKIT_UnLoadData(ESR_ABILITY,"FSA", 0);
    AIKIT_UnLoadData(ESR_ABILITY,"FSA", 1);
    
    printf("======================= ESR End ===========================\n");
}
