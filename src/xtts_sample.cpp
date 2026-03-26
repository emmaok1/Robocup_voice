#include "sample_common.h"


void TestXtts(const AIKIT_Callbacks& cbs)
{
    AIKIT_ParamBuilder *paramBuilder = nullptr;
    AIKIT_DataBuilder *dataBuilder = nullptr;
    string entext = "hello everyone, this is catherine speeking";
    string cntext = "今天天气很好，很适合出去玩。";
    AIKIT_HANDLE *handle = nullptr;
    AiText *aiText_raw = nullptr;
    ttsFinished = false;
    const char *role = "xiaoyan";
    // const char *role = "catherine";

    printf("======================= Xtts Start ===========================\n");

    AIKIT_RegisterAbilityCallback(XTTS_ABILITY, cbs);

    paramBuilder = AIKIT_ParamBuilder::create();
    paramBuilder->clear();
    paramBuilder->param("vcn", role, strlen(role));      // 必选参数，60020：xiaoyan发音人60030：xiaofeng发音人69010：john英文发音人69020：catherine英文发音人
    paramBuilder->param("vcnModel", role, strlen(role)); // 必选参数，取值与vcn保持一致
    paramBuilder->param("language", 1);                  // 必须参数，1是中文，2是英文，是英文时，对应文本也得是英文
    paramBuilder->param("speed",100); //可选参数，默认为0
    paramBuilder->param("pitch",100); //可选参数，默认为0
    paramBuilder->param("volume",100);//可选参数，默认为0
    paramBuilder->param("textEncoding", "UTF-8", strlen("UTF-8")); // 可选参数，文本编码格式，默认为65001，UTF8格式
    int ret = AIKIT_Start(XTTS_ABILITY, AIKIT_Builder::build(paramBuilder), nullptr, &handle);
    printf("AIKIT_Start:%d\n", ret);
    if (ret != 0)
    {
        goto exit;
    }
    dataBuilder = AIKIT_DataBuilder::create();
    dataBuilder->clear();
    aiText_raw = AiText::get("text")->data(cntext.c_str(), cntext.length())->once()->valid();
    dataBuilder->payload(aiText_raw);

    fin = fopen("./xtts_output.pcm", "wb");
    if (fin == nullptr)
    {
        printf("fopen output.pcm fail.\n");
        goto exit;
    }
    ret = AIKIT_Write(handle, AIKIT_Builder::build(dataBuilder));
    printf("AIKIT_Write:%d\n", ret);
    if (ret != 0)
    {
        fclose(fin);
        goto exit;
    }

    while (ttsFinished != true)
    {
        usleep(1000);
    }

    ret = AIKIT_End(handle);

exit:
    if (fin != nullptr)
    {
        fclose(fin);
        fin = nullptr;
    }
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
    printf("======================= Xtts End ===========================\n");
}