#include <ros/ros.h>
#include <std_msgs/String.h>
#include <alsa/asoundlib.h>
#include "sample_common.h"

using namespace AIKIT;

// TTS 合成回调，接收音频数据并写入 ALSA 播放
static void tts_output_cb(const char* data, unsigned long len, void* user) {
    // 将音频数据通过 ALSA 播放
    snd_pcm_t* handle = (snd_pcm_t*)user;
    snd_pcm_writei(handle, data, len / 2);  // 假设 16bit PCM
}

class XttsNode {
public:
    XttsNode(ros::NodeHandle &nh) : nh_(nh) {
        tts_sub_ = nh_.subscribe("/xf_tts", 10, &XttsNode::ttsCallback, this);
        // 初始化 ALSA 设备
        snd_pcm_open(&pcm_handle_, "default", SND_PCM_STREAM_PLAYBACK, 0);
        snd_pcm_set_params(pcm_handle_, SND_PCM_FORMAT_S16_LE,
                           SND_PCM_ACCESS_RW_INTERLEAVED, 1, 16000, 1, 500000);
        // 注册 TTS 回调
        AIKIT_RegisterAbilityCallback(XTTS_ABILITY, {tts_output_cb, (void*)pcm_handle_});
    }

    ~XttsNode() {
        if (pcm_handle_) snd_pcm_close(pcm_handle_);
    }

    void ttsCallback(const std_msgs::StringConstPtr &msg) {
        std::string text = msg->data;
        if (text.empty()) return;

        // 构建 TTS 参数
        AIKIT_ParamBuilder *paramBuilder = AIKIT_ParamBuilder::create();
        paramBuilder->param("vcn", "xiaoyan", strlen("xiaoyan"));
        paramBuilder->param("vcnModel", "xiaoyan", strlen("xiaoyan"));
        paramBuilder->param("language", 1);
        paramBuilder->param("speed", 50);
        paramBuilder->param("pitch", 50);
        paramBuilder->param("volume", 50);
        paramBuilder->param("textEncoding", "UTF-8", strlen("UTF-8"));

        AIKIT_HANDLE *handle = nullptr;
        AIKIT_Start(XTTS_ABILITY, AIKIT_Builder::build(paramBuilder), nullptr, &handle);

        AIKIT_DataBuilder *dataBuilder = AIKIT_DataBuilder::create();
        AiText *aiText_raw = AiText::get("text")->data(text.c_str(), text.length())->once()->valid();
        dataBuilder->payload(aiText_raw);

        AIKIT_Write(handle, AIKIT_Builder::build(dataBuilder));

        // 等待合成完成（简单轮询，实际可用条件变量）
        while (!ttsFinished) usleep(1000);

        AIKIT_End(handle);
        delete paramBuilder;
        delete dataBuilder;
    }

private:
    ros::NodeHandle nh_;
    ros::Subscriber tts_sub_;
    snd_pcm_t* pcm_handle_ = nullptr;
};

int main(int argc, char** argv) {
    ros::init(argc, argv, "xtts_node");
    ros::NodeHandle nh;
    XttsNode node(nh);
    ros::spin();
    return 0;
}