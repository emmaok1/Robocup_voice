/*
 * 姓名识别对话管理节点 (支持终止功能版本)
 * 职责：
 * 1. 接收外部指令，启动对话流程。
 * 2. 管理对话状态（正在问名字、正在确认名字等）。
 * 3. 根据识别结果，进行逻辑判断和状态转移。
 * 4. 控制机器人说话（TTS）和听写（调用yuyin_recognizer）。
 * 5. 处理超时，重复提问。
 * 6. 发布最终确认的姓名。
 * 7. 支持外部终止命令，立即停止当前对话流程。
 */
#include "ros/ros.h"
#include "std_msgs/String.h"
#include <string>
#include <vector>
#include <stdexcept> // 用于 std::stoi 的异常处理

class NameDialogueManager {
public:
    // 对话状态枚举
    enum State {
        IDLE,           // 空闲，等待任务
        ASKING_NAME,    // 已提问"你叫什么名字"，等待回答
        CONFIRMING_NAME // 已提问"请问是吗"，等待确认
    };

    NameDialogueManager(ros::NodeHandle& nh) : nh_(nh), current_state_(IDLE), is_terminated_(false) {
        // 初始化关键词列表
        known_names_ = {"张三", "李四", "王五"};

        // 初始化ROS接口
        // 接收外部指令，启动整个流程
        start_dialogue_sub_ = nh_.subscribe("/dialogue/ask_name", 10, &NameDialogueManager::startDialogueCallback, this);
        
        // 接收终止指令，立即停止对话流程
        stop_dialogue_sub_ = nh_.subscribe("/dialogue/stop", 10, &NameDialogueManager::stopDialogueCallback, this);
        
        // 接收来自底层识别节点的结果
        voice_result_sub_ = nh_.subscribe("/voice/stt_result", 10, &NameDialogueManager::voiceResultCallback, this);
        
        // 发布TTS文本，让机器人说话
        tts_pub_ = nh_.advertise<std_msgs::String>("/xf_tts", 10);
        
        // 发布指令，让底层节点开始听写
        start_listen_pub_ = nh_.advertise<std_msgs::String>("/voice/start_listen", 10);
        
        // 发布最终确认的名字
        name_result_pub_ = nh_.advertise<std_msgs::String>("/dialogue/confirmed_name", 10);
        
        // 发布对话状态（可选，用于通知主程序）
        dialogue_status_pub_ = nh_.advertise<std_msgs::String>("/dialogue/status", 10);

        // 创建一个一次性的超时定时器，但不启动它
        timeout_timer_ = nh_.createTimer(ros::Duration(7.0), &NameDialogueManager::timeoutCallback, this, true, false);

        ROS_INFO("Name Dialogue Manager is ready (with stop support).");
    }

private:
    void startDialogueCallback(const std_msgs::StringConstPtr& msg) {
        // 如果当前不是空闲状态，忽略新的启动命令（避免重复启动）
        if (current_state_ != IDLE) {
            ROS_WARN("Already in dialogue process. Ignoring start command.");
            return;
        }
        
        ROS_INFO("Received start dialogue command.");
        is_terminated_ = false;  // 重置终止标志
        
        // 发布状态通知
        publishStatus("dialogue_started");
        
        transitionToState(ASKING_NAME);
    }
    
    void stopDialogueCallback(const std_msgs::StringConstPtr& msg) {
        ROS_INFO("Received stop dialogue command. Terminating current dialogue...");
        
        // 设置终止标志
        is_terminated_ = true;
        
        // 立即停止所有定时器
        timeout_timer_.stop();
        
        // 清理当前对话相关的数据
        candidate_name_.clear();
        last_spoken_phrase_.clear();
        
        // 发布状态通知
        publishStatus("dialogue_terminated");
        
        // 返回空闲状态
        current_state_ = IDLE;
        
        ROS_INFO("Dialogue terminated. Returned to IDLE state.");
    }

    void voiceResultCallback(const std_msgs::StringConstPtr& msg) {
        // 如果对话已被终止，忽略语音识别结果
        if (is_terminated_ || current_state_ == IDLE) {
            ROS_DEBUG("Ignoring voice result (dialogue is terminated or idle).");
            return;
        }
        
        // 只要收到语音结果，就先停止超时计时器
        timeout_timer_.stop();

        std::string raw_result = msg->data;
        ROS_INFO("Received voice result: '%s'", raw_result.c_str());

        // 如果是超时（空字符串），直接重新提问
        if (raw_result.empty()) {
            ROS_WARN("Result is empty (timeout). Repeating last question.");
            speakAndListen1(last_spoken_phrase_);
            return;
        }

        // *** MODIFICATION START: 解析置信度和输入文本 ***
        int confidence = 0;
        std::string result_text;

        size_t conf_pos = raw_result.find("confidence=");
        size_t input_pos = raw_result.find("input=");

        if (conf_pos != std::string::npos && input_pos != std::string::npos) {
            // 提取置信度字符串
            size_t conf_end_pos = raw_result.find(" ", conf_pos);
            if (conf_end_pos == std::string::npos) { // 如果后面没有空格，就取到字符串末尾
                conf_end_pos = raw_result.length();
            }
            std::string conf_str = raw_result.substr(conf_pos + 11, conf_end_pos - (conf_pos + 11));
            
            // 提取输入文本
            result_text = raw_result.substr(input_pos + 6);

            // 转换置信度为整数
            try {
                confidence = std::stoi(conf_str);
            } catch (const std::exception& e) {
                ROS_ERROR("Failed to parse confidence: %s. Raw string: '%s'", e.what(), raw_result.c_str());
                return; // 解析失败，忽略此结果
            }
        } else {
            ROS_WARN("Voice result format is not as expected. Treating whole string as input. Raw string: '%s'", raw_result.c_str());
            // 如果格式不符，为了兼容性，将整个字符串作为结果处理，置信度为0（默认不满足条件）
            result_text = raw_result;
        }
        
        // 检查置信度是否大于40
        if (confidence <= 40) {
            ROS_INFO("Confidence is %d (<= 40). Ignoring the result.", confidence);
            speakAndListen1("没听清,请大声点"); // 提示用户重说
            return; // 不处理此结果
        }
        ROS_INFO("Result '%s' passed confidence check (confidence=%d).", result_text.c_str(), confidence);
        // *** MODIFICATION END ***


        switch (current_state_) {
            case ASKING_NAME: {
                bool name_found = false;
                for (const auto& name : known_names_) {
                    // 使用解析后的 result_text 进行判断
                    if (result_text.find(name) != std::string::npos) {
                        candidate_name_ = name;
                        name_found = true;
                        break;
                    }
                }

                if (name_found) {
                    // 找到了名字，进入确认状态
                    transitionToState(CONFIRMING_NAME);
                } else {
                    // 没找到，重新问名字
                    speakAndListen3("没听清,请问你叫什么名字");
                }
                break;
            }

            case CONFIRMING_NAME: {
                // 优先判断否定词
                if (result_text.find("否") != std::string::npos) {
                    // 用户明确否认，回到最初状态，重新问名字
                    ROS_INFO("User denied. Restarting process.");
                    transitionToState(ASKING_NAME);
                } 
                // 再判断肯定词
                else if (result_text.find("是") != std::string::npos || 
                           result_text.find("对") != std::string::npos) {
                    // 用户确认
                    ROS_INFO("Confirmation successful. Final name: %s", candidate_name_.c_str());
                    std_msgs::String final_name_msg;
                    final_name_msg.data = candidate_name_;
                    name_result_pub_.publish(final_name_msg);
                    
                    // 发布成功状态
                    publishStatus("name_confirmed:" + candidate_name_);
                    
                    speak("好的。");
                    transitionToState(IDLE); // 任务完成，返回空闲状态
                } 
                // 如果两种关键词都没有，则认为回答不明确
                else {
                    // 回答不明确，回到最初状态，重新问名字
                    ROS_INFO("Unclear response. Restarting process.");
                    transitionToState(ASKING_NAME);
                }
                break;
            }
            
            case IDLE:
                // 在空闲状态不应该收到语音结果，忽略
                break;
        }
    }

    void timeoutCallback(const ros::TimerEvent& event) {
        // 如果对话已被终止，不执行超时处理
        if (is_terminated_) {
            return;
        }
        
        if (current_state_ != IDLE) {
            ROS_WARN("Timeout reached. Repeating last question.");
            // 重复上一次说的话，并重启监听和计时
            speakAndListen1(last_spoken_phrase_);
        }
    }

    // 核心的状态转移函数
    void transitionToState(State new_state) {
        // 如果对话已被终止，不执行状态转移（除非是转到IDLE）
        if (is_terminated_ && new_state != IDLE) {
            ROS_DEBUG("Dialogue is terminated. Skipping state transition.");
            return;
        }
        
        current_state_ = new_state;
        ROS_INFO("Transitioning to state: %d", static_cast<int>(new_state));
        
        switch (new_state) {
            case IDLE:
                candidate_name_.clear();
                last_spoken_phrase_.clear();
                timeout_timer_.stop();
                is_terminated_ = false;  // 重置终止标志
                break;
            
            case ASKING_NAME:
                speakAndListen1("请问你叫什么名字");
                break;

            case CONFIRMING_NAME:
                {
                    std::string question = "我听到了" + candidate_name_ + ",请问是吗 请回答 是 或 否";
                    speakAndListen2(question);
                }
                break;
        }
    }
    
    // 封装"说话并开始听"的通用操作
    void speakAndListen1(const std::string& text) {
        // 如果对话已被终止，不执行
        if (is_terminated_) {
            return;
        }
        
        speak(text);
        
        // 给机器人一点时间把话说完
        ros::Duration(2.0).sleep(); 
        
        // 再次检查是否被终止（在等待期间可能收到终止命令）
        if (is_terminated_) {
            return;
        }
        
        // 开始听
        std_msgs::String listen_msg;
        listen_msg.data = "start";
        start_listen_pub_.publish(listen_msg);

        // 启动超时计时器
        timeout_timer_.start();
    }

    void speakAndListen2(const std::string& text) {
        // 如果对话已被终止，不执行
        if (is_terminated_) {
            return;
        }
        
        speak(text);
        
        // 给机器人一点时间把话说完
        ros::Duration(5.5).sleep(); 
        
        // 再次检查是否被终止
        if (is_terminated_) {
            return;
        }
        
        // 开始听
        std_msgs::String listen_msg;
        listen_msg.data = "start";
        start_listen_pub_.publish(listen_msg);

        // 启动超时计时器
        timeout_timer_.start();
    }
    
    void speakAndListen3(const std::string& text) {
        // 如果对话已被终止，不执行
        if (is_terminated_) {
            return;
        }
        
        speak(text);
        
        // 给机器人一点时间把话说完
        ros::Duration(3).sleep(); 
        
        // 再次检查是否被终止
        if (is_terminated_) {
            return;
        }
        
        // 开始听
        std_msgs::String listen_msg;
        listen_msg.data = "start";
        start_listen_pub_.publish(listen_msg);

        // 启动超时计时器
        timeout_timer_.start();
    }

    // 封装"说话"的通用操作
    void speak(const std::string& text) {
        last_spoken_phrase_ = text; // 记录最后说的话，用于超时重播
        std_msgs::String tts_msg;
        tts_msg.data = text;
        tts_pub_.publish(tts_msg);
        ROS_INFO("Speaking: '%s'", text.c_str());
    }
    
    // 发布对话状态
    void publishStatus(const std::string& status) {
        std_msgs::String status_msg;
        status_msg.data = status;
        dialogue_status_pub_.publish(status_msg);
    }

    ros::NodeHandle& nh_;
    State current_state_;
    std::string candidate_name_;
    std::string last_spoken_phrase_;
    std::vector<std::string> known_names_;
    bool is_terminated_;  // 终止标志

    ros::Subscriber start_dialogue_sub_;
    ros::Subscriber stop_dialogue_sub_;  // 新增：终止命令订阅者
    ros::Subscriber voice_result_sub_;
    ros::Publisher tts_pub_;
    ros::Publisher start_listen_pub_;
    ros::Publisher name_result_pub_;
    ros::Publisher dialogue_status_pub_;  // 新增：状态发布者
    ros::Timer timeout_timer_;
};

int main(int argc, char* argv[]) {
    setlocale(LC_ALL, ""); // 增加这一行来帮助处理中文locale
    ros::init(argc, argv, "name_dialogue_manager");
    ros::NodeHandle nh;
    NameDialogueManager manager(nh);
    ros::spin();
    return 0;
}