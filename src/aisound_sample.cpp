#include "sample_common.h"

void TestAisound(const AIKIT_Callbacks& cbs)
{
    AIKIT_ParamBuilder *paramBuilder = nullptr;
    AIKIT_DataBuilder *dataBuilder = nullptr;
    AIKIT_HANDLE *handle = nullptr;
    AiText *aiText_raw = nullptr;
    string text = "hello";
    int ret = 0;
    ttsFinished = false;

    printf("======================= Aisound Start ===========================\n");
    AIKIT_RegisterAbilityCallback(AISOUND_ABILITY, cbs);

    fin = fopen("aisound_output.pcm", "w+");
    if (fin == nullptr)
    {
        printf("open output.pcm fail\n");
        goto exit;
    }

    paramBuilder = AIKIT_ParamBuilder::create();
    paramBuilder->param("vcn", "xiaoyan", strlen("xiaoyan"));      // 必选参数，支持中文xiaoyan 英文发音人catherine
    paramBuilder->param("speed", 50);                              // 可选参数，默认为50
    paramBuilder->param("pitch", 50);                              // 可选参数，默认为50
    paramBuilder->param("volume", 50);                             // 可选参数，默认为50
    paramBuilder->param("textEncoding", "UTF-8", strlen("UTF-8")); // 可选参数，文本编码格式，支持UTF-8 默认为GBK
    ret = AIKIT_Start(AISOUND_ABILITY, AIKIT_Builder::build(paramBuilder), nullptr, &handle);
    printf("AIKIT_Start:%d\n", ret);
    if (ret != 0)
    {
        goto exit;
    }

    dataBuilder = AIKIT_DataBuilder::create();
    aiText_raw = AiText::get("text")->data(text.c_str(), text.length())->valid();
    dataBuilder->payload(aiText_raw);
    ret = AIKIT_Write(handle, AIKIT_Builder::build(dataBuilder));
    printf("AIKIT_Write:%d\n", ret);
    if (ret != 0)
    {
        goto exit;
    }

    while (ttsFinished != true)
    {
        usleep(1000);
    }
    // 想终止或者重启会话时，才调用AIKIT_End释放此路会话所占资源
    ret = AIKIT_End(handle);

exit:
    if(handle != nullptr)
        AIKIT_End(handle);
    if (paramBuilder != nullptr)
    {
        delete paramBuilder;
        paramBuilder = nullptr;
    }

    if (dataBuilder != nullptr)
    {
        delete dataBuilder;
        dataBuilder = nullptr;
    }

    if (fin != nullptr)
    {
        fclose(fin);
    }
    // 程序真正退出时，才调用AIKIT_UnInit释放所有资源
    printf("======================= Aisound End ===========================\n");
}