/*
 * 语音识别底层节点 (优化版)
 * 职责：
 * 1. 初始化并维护科大讯飞SDK。
 * 2. 接收 /start_listen 指令，启动一次听写。
 * 3. 将听写结果发布到 /voice/stt_result 话题。
 * 4. 不包含任何上层对话逻辑。
 */
#include "ros/ros.h"
#include <string>
#include <vector>
#include "../include/qisr.h"
#include "msp_cmn.h"
#include "msp_errors.h"
#include "speech_recognizer.h"
#include "std_msgs/String.h"

// 保持你的路径不变
const char * ASR_RES_PATH     = "fo|/home/zkw/general_service/src/voice/bin/msc/res/asr/common.jet";
const char * GRM_BUILD_PATH   = "/home/zkw/general_service/src/voice/bin/msc/res/asr/GrmBuilld";
const char * GRM_FILE         = "/home/panghong/catkin_ws/src/voice/bin/call.bnf";

#define BUFFER_SIZE	4096

// --- 全局变量和回调函数，用于对接C风格的SDK ---
// 使用静态全局变量来简化回调函数对ROS Publisher的访问
static ros::Publisher g_result_pub; 
static bool g_is_recognized = false;

typedef struct _UserData {
    int     build_fini;
    int     errcode;
    char    grammar_id[32];
} UserData;

// 当SDK有识别结果时被调用
static void on_result(const char *result, char is_last) {
    if (result) {
        g_is_recognized = true;
        std_msgs::String result_msg;
        result_msg.data = result;
        if (g_result_pub) {
            g_result_pub.publish(result_msg);
        }
        ROS_INFO("Recognizer result: [ %s ]", result);
    }
}

// 当SDK检测到语音结束时被调用
void on_speech_end(int reason) {
    if (reason == END_REASON_VAD_DETECT) {
        ROS_INFO("Speaking done.");
    } else {
        ROS_WARN("Recognizer error, reason: %d", reason);
    }
}

void on_speech_begin() {
    g_is_recognized = false;
    ROS_INFO("Start Listening...");
}

// SDK构建语法的回调
int build_grm_cb(int ecode, const char *info, void *udata) {
    UserData *grm_data = (UserData *)udata;
    if (grm_data) {
        grm_data->build_fini = 1;
        grm_data->errcode = ecode;
    }
    if (MSP_SUCCESS == ecode && info) {
        ROS_INFO("Build grammar success! Grammar ID: %s", info);
        if (grm_data) strncpy(grm_data->grammar_id, info, 32 - 1);
    } else {
        ROS_ERROR("Build grammar failed! Code: %d", ecode);
    }
    return 0;
}

// 封装了SDK的类
class YuyinRecognizer {
public:
    YuyinRecognizer(ros::NodeHandle &nh) {
        // 全局发布者赋值
        g_result_pub = nh.advertise<std_msgs::String>("/voice/stt_result", 10);
        
        // 订阅启动指令
        start_listen_sub_ = nh.subscribe("/voice/start_listen", 10, &YuyinRecognizer::startListenCallback, this);

        if (!initializeSDK()) {
            ROS_ERROR("Failed to initialize iFlytek SDK. Shutting down.");
            ros::shutdown();
        }
    }

    ~YuyinRecognizer() {
        MSPLogout();
        ROS_INFO("iFlytek SDK logged out.");
    }

    void startListenCallback(const std_msgs::StringConstPtr& msg) {
        ROS_INFO("Received start listen command.");
        
        char asr_params[1024] = {NULL};
        snprintf(asr_params, 1024 - 1,
            "engine_type=local,asr_res_path=%s,sample_rate=%d,grm_build_path=%s,local_grammar=%s,result_type=plain,result_encoding=UTF-8",
            ASR_RES_PATH, 16000, GRM_BUILD_PATH, asr_data_.grammar_id);

        struct speech_rec iat;
        struct speech_rec_notifier recnotifier = {on_result, on_speech_begin, on_speech_end};

        int ret = sr_init(&iat, asr_params, SR_MIC, &recnotifier);
        if (ret) {
            ROS_ERROR("sr_init failed, code: %d", ret);
            return;
        }

        ret = sr_start_listening(&iat);
        if (ret) {
            ROS_ERROR("sr_start_listening failed, code: %d", ret);
            sr_uninit(&iat);
            return;
        }

        // 听4秒。这个时间可以根据需要调整
        ros::Duration(4.0).sleep();

        ret = sr_stop_listening(&iat);
        if (ret) {
            ROS_ERROR("sr_stop_listening failed, code: %d", ret);
        }
        
        sr_uninit(&iat);

        // 如果4秒后没有任何识别结果，也发布一个空消息，让上层知道超时了
        if (!g_is_recognized) {
            ROS_WARN("No speech recognized within the time limit.");
            std_msgs::String empty_msg;
            empty_msg.data = ""; // 空字符串表示超时或无结果
            g_result_pub.publish(empty_msg);
        }
    }

private:
    bool initializeSDK() {
        const char *login_params = "appid = c2c2c1e1"; // 你的APPID
        int ret = MSPLogin(NULL, NULL, login_params);
        if (MSP_SUCCESS != ret) {
            ROS_ERROR("MSPLogin failed, code: %d", ret);
            return false;
        }
        ROS_INFO("iFlytek SDK login success.");

        memset(&asr_data_, 0, sizeof(UserData));
        
        // --- 构建语法 ---
        FILE *grm_file = fopen(GRM_FILE, "rb");
        if (!grm_file) {
            ROS_ERROR("Failed to open grammar file: %s", GRM_FILE);
            MSPLogout();
            return false;
        }
        fseek(grm_file, 0, SEEK_END);
        unsigned int len = ftell(grm_file);
        fseek(grm_file, 0, SEEK_SET);
        char *grm_content = new char[len + 1];
        fread(grm_content, 1, len, grm_file);
        grm_content[len] = '\0';
        fclose(grm_file);

        char build_params[1024] = {NULL};
        snprintf(build_params, 1024-1, "engine_type=local,asr_res_path=%s,sample_rate=%d,grm_build_path=%s",
                 ASR_RES_PATH, 16000, GRM_BUILD_PATH);
        
        ret = QISRBuildGrammar("bnf", grm_content, len, build_params, build_grm_cb, &asr_data_);
        delete[] grm_content;

        if (MSP_SUCCESS != ret) {
            ROS_ERROR("QISRBuildGrammar failed, code: %d", ret);
            MSPLogout();
            return false;
        }

        // 等待语法构建完成
        while (1 != asr_data_.build_fini) {
            ros::Duration(0.1).sleep();
        }

        if (MSP_SUCCESS != asr_data_.errcode) {
            ROS_ERROR("Grammar build failed, errcode: %d", asr_data_.errcode);
            MSPLogout();
            return false;
        }

        return true;
    }

    ros::Subscriber start_listen_sub_;
    UserData asr_data_;
};

int main(int argc, char* argv[]) {
    ros::init(argc, argv, "yuyin_recognizer");
    ros::NodeHandle nh;
    YuyinRecognizer recognizer(nh);
    ros::spin();
    return 0;
}