#include <ros/ros.h>
#include <std_msgs/String.h>
#include <string>
#include <cstring>
#include <unistd.h>
#include <alsa/asoundlib.h>
#include "sample_common.h"

using namespace AIKIT;

// 全局标志，用于等待 TTS 合成完成
static bool tts_finished = false;

// TTS 回调函数，接收音频数据并播放
static void tts_audio_callback(const char* data, unsigned long len, void* user) {
    snd_pcm_t* handle = (snd_pcm_t*)user;
    if (!handle || !data || len == 0) return;
    // 假设音频格式为 16kHz, 16bit, mono
    int frames = len / 2;  // 16bit = 2 bytes per sample
    snd_pcm_writei(handle, data, frames);
}

// TTS 结束回调
static void tts_end_callback() {
    tts_finished = true;
}

class XttsNode {
public:
    XttsNode(ros::NodeHandle& nh) : nh_(nh) {
        // 订阅 /xf_tts 话题
        tts_sub_ = nh_.subscribe("/xf_tts", 10, &XttsNode::ttsCallback, this);

        // 初始化 ALSA 设备
        if (snd_pcm_open(&pcm_handle_, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0) {
            ROS_ERROR("Failed to open ALSA device");
            return;
        }
        snd_pcm_set_params(pcm_handle_,
            SND_PCM_FORMAT_S16_LE,          // 16bit PCM
            SND_PCM_ACCESS_RW_INTERLEAVED,
            1,                              // mono
            16000,                          // 16kHz
            1,                              // 允许重采样
            500000);                        // 0.5s 缓冲

        // 注册 XTTS 回调
        AIKIT_Callbacks cbs;
        cbs.on_output = tts_audio_callback;
        cbs.on_end = tts_end_callback;
        cbs.user_data = pcm_handle_;
        AIKIT_RegisterAbilityCallback(XTTS_ABILITY, cbs);

        ROS_INFO("XTTS node ready, listening on /xf_tts");
    }

    ~XttsNode() {
        if (pcm_handle_) snd_pcm_close(pcm_handle_);
    }

    void ttsCallback(const std_msgs::StringConstPtr& msg) {
        std::string text = msg->data;
        if (text.empty()) return;

        ROS_INFO("TTS received: %s", text.c_str());

        // 准备合成参数
        AIKIT_ParamBuilder* paramBuilder = AIKIT_ParamBuilder::create();
        paramBuilder->param("vcn", "xiaoyan", strlen("xiaoyan"));          // 发音人
        paramBuilder->param("vcnModel", "xiaoyan", strlen("xiaoyan"));     // 模型
        paramBuilder->param("language", 1);                                // 中文
        paramBuilder->param("speed", 50);
        paramBuilder->param("pitch", 50);
        paramBuilder->param("volume", 50);
        paramBuilder->param("textEncoding", "UTF-8", strlen("UTF-8"));

        AIKIT_HANDLE* handle = nullptr;
        int ret = AIKIT_Start(XTTS_ABILITY, AIKIT_Builder::build(paramBuilder), nullptr, &handle);
        if (ret != 0) {
            ROS_ERROR("AIKIT_Start failed: %d", ret);
            delete paramBuilder;
            return;
        }

        // 构建数据
        AIKIT_DataBuilder* dataBuilder = AIKIT_DataBuilder::create();
        AiText* aiText_raw = AiText::get("text")->data(text.c_str(), text.length())->once()->valid();
        dataBuilder->payload(aiText_raw);

        // 开始合成
        tts_finished = false;
        ret = AIKIT_Write(handle, AIKIT_Builder::build(dataBuilder));
        if (ret != 0) {
            ROS_ERROR("AIKIT_Write failed: %d", ret);
            AIKIT_End(handle);
            delete paramBuilder;
            delete dataBuilder;
            return;
        }

        // 等待合成完成（最多等待30秒）
        int timeout = 0;
        while (!tts_finished && timeout < 300) {
            usleep(100000); // 0.1s
            timeout++;
        }
        if (!tts_finished) {
            ROS_WARN("TTS timeout, stopping");
        }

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
    setlocale(LC_ALL, "");
    ros::init(argc, argv, "xf_tts_node");
    ros::NodeHandle nh;

    // 初始化 AIKIT SDK（可能需要调用一次全局初始化，根据 SDK 要求）
    // AIKIT_Init();  // 如果 SDK 需要，请取消注释

    XttsNode node(nh);
    ros::spin();

    // 程序退出前清理 SDK
    // AIKIT_UnInit();
    return 0;
}