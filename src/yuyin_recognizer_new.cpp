/*
 * 语音识别底层节点 (基于 AIKIT SDK)
 * 职责：
 * 1. 初始化科大讯飞 AIKIT SDK。
 * 2. 接收 /voice/start_listen 指令，启动一次听写。
 * 3. 将听写结果（含置信度）发布到 /voice/stt_result 话题。
 */

#include <ros/ros.h>
#include <std_msgs/String.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <chrono>

// 科大讯飞 SDK 头文件（根据实际路径调整）
#include "speech_recognizer.h"
#include "sample_common.h"

using namespace AIKIT;

// 全局 ROS 发布者，用于在回调中发布结果
static ros::Publisher g_result_pub;
static std::atomic<bool> g_has_result{false};
static std::string g_result_text;
static std::mutex g_result_mutex;
static std::condition_variable g_result_cv;

// 修改后的 ESRGetRlt 函数，将结果发布到 ROS
int ESRGetRlt(AIKIT_HANDLE *handle, AIKIT_DataBuilder *dataBuilder)
{
    int ret = 0;
    AIKIT_OutputData *output = nullptr;
    AIKIT_InputData *input_data = AIKIT_Builder::build(dataBuilder);
    ret = AIKIT_Write(handle, input_data);
    if (ret != 0)
    {
        printf("AIKIT_Write:%d\n", ret);
        return ret;
    }
    ret = AIKIT_Read(handle, &output);
    if (ret != 0)
    {
        printf("AIKIT_Read:%d\n", ret);
        return ret;
    }

    if (output != nullptr)
    {
        AIKIT_BaseData *node = output->node;
        std::string result_msg;
        while (node != nullptr && node->value != nullptr)
        {
            // 拼接 key:value 格式，例如 "confidence=85 input=张三"
            result_msg += std::string(node->key) + "=" + std::string((char*)node->value, node->len) + " ";
            // 当 status == 2 表示最终结果
            if (node->status == 2)
            {
                // 发布结果
                std_msgs::String ros_msg;
                ros_msg.data = result_msg;
                if (g_result_pub)
                {
                    g_result_pub.publish(ros_msg);
                    ROS_INFO("Recognizer result: %s", result_msg.c_str());
                }
                // 设置结果标志
                {
                    std::lock_guard<std::mutex> lock(g_result_mutex);
                    g_result_text = result_msg;
                    g_has_result = true;
                }
                g_result_cv.notify_one();
            }
            node = node->next;
        }
    }

    return ret;
}

// 以下为原有的 speech_recognizer 相关代码（略作修改以适配全局发布者）
// 由于原文件已经包含完整的录音和识别回调，此处只保留必要部分
// 原代码中的 sr_init_ex, sr_init, sr_start_listening, sr_stop_listening, sr_write_audio_data, sr_uninit 等函数保持不变
// 但需要在 sr_write_audio_data 中调用修改后的 ESRGetRlt（已修改）

// 注意：原文件中的 record_cb 和 sr_write_audio_data 函数中调用了 ESRGetRlt，
// 由于 ESRGetRlt 现在使用了全局 g_result_pub，所以无需额外修改。

// 为了简洁，这里只列出需要修改的函数，其余函数保持原样（假设已包含在项目中）
// 实际使用时，请将整个原始文件复制过来，并确保上述 ESRGetRlt 替换原版本。

// 假设原始代码已经包含 sr_init 等函数，我们只需要在节点类中调用它们

class YuyinRecognizerNode
{
public:
    YuyinRecognizerNode(ros::NodeHandle &nh) : nh_(nh), is_listening_(false)
    {
        // 发布识别结果话题
        g_result_pub = nh_.advertise<std_msgs::String>("/voice/stt_result", 10);

        // 订阅启动指令
        start_listen_sub_ = nh_.subscribe("/voice/start_listen", 10, &YuyinRecognizerNode::startListenCallback, this);

        ROS_INFO("YuyinRecognizerNode initialized (AIKIT SDK).");
    }

    ~YuyinRecognizerNode()
    {
        // 确保资源释放
        if (is_listening_)
        {
            stopListening();
        }
        // 注意：SDK 的全局清理可能需要调用 AIKIT_UnInit，但通常在程序退出时进行
        // 这里假设主函数结束后会自动清理，或者我们可以在此调用 AIKIT_UnInit
        // AIKIT_UnInit(); // 如果提供了该函数
    }

    void startListenCallback(const std_msgs::StringConstPtr &msg)
    {
        if (is_listening_)
        {
            ROS_WARN("Already listening, ignoring start command.");
            return;
        }

        ROS_INFO("Received start listen command, starting recognition...");
        startListening();
    }

private:
    void startListening()
    {
        // 重置结果标志
        g_has_result = false;
        {
            std::lock_guard<std::mutex> lock(g_result_mutex);
            g_result_text.clear();
        }

        // 初始化识别器（使用 ESR 能力，假设需要加载语法）
        // 此处需要指定语法文件数量，实际应用中可能需要从参数服务器读取
        int count = 1; // 假设只有一个语法文件
        int ret = sr_init(&sr_, count, ESR_ABILITY, SR_MIC);
        if (ret != 0)
        {
            ROS_ERROR("sr_init failed: %d", ret);
            return;
        }

        // 开始录音识别
        ret = sr_start_listening(&sr_);
        if (ret != 0)
        {
            ROS_ERROR("sr_start_listening failed: %d", ret);
            sr_uninit(&sr_);
            return;
        }

        is_listening_ = true;

        // 设置超时定时器（5秒）
        ros::Timer timer = nh_.createTimer(ros::Duration(5.0), [this](const ros::TimerEvent &)
        {
            if (is_listening_ && !g_has_result)
            {
                ROS_WARN("Recognition timeout, no result.");
                stopListening();
                // 发布空结果表示超时
                std_msgs::String empty_msg;
                empty_msg.data = "";
                g_result_pub.publish(empty_msg);
            }
        }, true); // one-shot

        // 等待结果或超时
        std::unique_lock<std::mutex> lock(g_result_mutex);
        g_result_cv.wait_for(lock, std::chrono::seconds(6), []{ return g_has_result.load(); });

        // 如果已经有结果，停止录音（由回调中已停止，这里确保停止）
        if (is_listening_)
        {
            stopListening();
        }

        // 清理识别器
        sr_uninit(&sr_);
    }

    void stopListening()
    {
        if (!is_listening_)
            return;
        sr_stop_listening(&sr_);
        is_listening_ = false;
    }

    ros::NodeHandle nh_;
    ros::Subscriber start_listen_sub_;
    struct speech_rec sr_;
    bool is_listening_;
};

int main(int argc, char *argv[])
{
    setlocale(LC_ALL, "");
    ros::init(argc, argv, "yuyin_recognizer");
    ros::NodeHandle nh;

    // 初始化 AIKIT SDK（假设需要调用一次）
    // 注意：原始代码中可能没有显式的全局初始化，但 AIKIT_Start 内部会处理
    // 如果 SDK 要求必须先调用 AIKIT_Init，则需要在此添加
    // AIKIT_Init();

    YuyinRecognizerNode node(nh);
    ros::spin();

    // 退出前清理 SDK
    // AIKIT_UnInit();

    return 0;
}