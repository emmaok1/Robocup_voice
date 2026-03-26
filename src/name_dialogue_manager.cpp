/*
 * 姓名识别对话管理节点 (支持终止功能版本)
 */
#include "ros/ros.h"
#include "std_msgs/String.h"
#include <string>
#include <vector>
#include <stdexcept>

class NameDialogueManager {
public:
    enum State {
        IDLE, ASKING_NAME, CONFIRMING_NAME
    };

    NameDialogueManager(ros::NodeHandle& nh) : nh_(nh), current_state_(IDLE), is_terminated_(false) {
        known_names_ = {"张三", "李四", "王五"};

        start_dialogue_sub_ = nh_.subscribe("/dialogue/ask_name", 10, &NameDialogueManager::startDialogueCallback, this);
        stop_dialogue_sub_ = nh_.subscribe("/dialogue/stop", 10, &NameDialogueManager::stopDialogueCallback, this);
        voice_result_sub_ = nh_.subscribe("/voice/stt_result", 10, &NameDialogueManager::voiceResultCallback, this);
        
        tts_pub_ = nh_.advertise<std_msgs::String>("/xf_tts", 10);
        start_listen_pub_ = nh_.advertise<std_msgs::String>("/voice/start_listen", 10);
        name_result_pub_ = nh_.advertise<std_msgs::String>("/dialogue/confirmed_name", 10);
        dialogue_status_pub_ = nh_.advertise<std_msgs::String>("/dialogue/status", 10);

        timeout_timer_ = nh_.createTimer(ros::Duration(7.0), &NameDialogueManager::timeoutCallback, this, true, false);
        ROS_INFO("Name Dialogue Manager is ready.");
    }

private:
    void startDialogueCallback(const std_msgs::StringConstPtr& msg) {
        if (current_state_ != IDLE) {
            ROS_WARN("Already in dialogue. Ignoring start.");
            return;
        }
        ROS_INFO("Received start dialogue command.");
        is_terminated_ = false;
        publishStatus("dialogue_started");
        transitionToState(ASKING_NAME);
    }

    void stopDialogueCallback(const std_msgs::StringConstPtr& msg) {
        ROS_INFO("Received stop command. Terminating...");
        is_terminated_ = true;
        timeout_timer_.stop();
        candidate_name_.clear();
        last_spoken_phrase_.clear();
        publishStatus("dialogue_terminated");
        current_state_ = IDLE;
    }

    void voiceResultCallback(const std_msgs::StringConstPtr& msg) {
        if (is_terminated_ || current_state_ == IDLE) return;
        timeout_timer_.stop();

        std::string raw = msg->data;
        ROS_INFO("Received voice: %s", raw.c_str());

        if (raw.empty()) {
            ROS_WARN("Timeout or empty result. Repeating last question.");
            speakAndListen(last_spoken_phrase_);
            return;
        }

        // 解析 confidence=xx input=xx
        int confidence = 0;
        std::string text;
        size_t conf_pos = raw.find("confidence=");
        size_t input_pos = raw.find("input=");
        if (conf_pos != std::string::npos && input_pos != std::string::npos) {
            size_t conf_end = raw.find(" ", conf_pos);
            if (conf_end == std::string::npos) conf_end = raw.length();
            std::string conf_str = raw.substr(conf_pos + 11, conf_end - (conf_pos + 11));
            try { confidence = std::stoi(conf_str); } catch(...) { return; }
            text = raw.substr(input_pos + 6);
        } else {
            text = raw;
        }

        if (confidence <= 40) {
            ROS_INFO("Low confidence (%d). Prompt again.", confidence);
            speakAndListen("没听清，请大声点");
            return;
        }

        switch (current_state_) {
            case ASKING_NAME: {
                bool found = false;
                for (const auto& name : known_names_) {
                    if (text.find(name) != std::string::npos) {
                        candidate_name_ = name;
                        found = true;
                        break;
                    }
                }
                if (found) transitionToState(CONFIRMING_NAME);
                else speakAndListen("没听清，请问你叫什么名字");
                break;
            }
            case CONFIRMING_NAME: {
                if (text.find("否") != std::string::npos) {
                    transitionToState(ASKING_NAME);
                } else if (text.find("是") != std::string::npos || text.find("对") != std::string::npos) {
                    ROS_INFO("Confirmed: %s", candidate_name_.c_str());
                    std_msgs::String msg;
                    msg.data = candidate_name_;
                    name_result_pub_.publish(msg);
                    publishStatus("name_confirmed:" + candidate_name_);
                    speak("好的。");
                    transitionToState(IDLE);
                } else {
                    transitionToState(ASKING_NAME);
                }
                break;
            }
            default: break;
        }
    }

    void timeoutCallback(const ros::TimerEvent&) {
        if (!is_terminated_ && current_state_ != IDLE) {
            ROS_WARN("Timeout, repeating last question.");
            speakAndListen(last_spoken_phrase_);
        }
    }

    void transitionToState(State new_state) {
        if (is_terminated_ && new_state != IDLE) return;
        current_state_ = new_state;
        switch (new_state) {
            case IDLE:
                candidate_name_.clear();
                last_spoken_phrase_.clear();
                timeout_timer_.stop();
                is_terminated_ = false;
                break;
            case ASKING_NAME:
                speakAndListen("请问你叫什么名字");
                break;
            case CONFIRMING_NAME:
                speakAndListen("我听到了" + candidate_name_ + "，请问是吗？请回答是或否");
                break;
        }
    }

    void speakAndListen(const std::string& text) {
        if (is_terminated_) return;
        speak(text);
        ros::Duration(2.0).sleep();
        if (is_terminated_) return;
        std_msgs::String listen_msg;
        listen_msg.data = "start";
        start_listen_pub_.publish(listen_msg);
        timeout_timer_.start();
    }

    void speak(const std::string& text) {
        last_spoken_phrase_ = text;
        std_msgs::String tts_msg;
        tts_msg.data = text;
        tts_pub_.publish(tts_msg);
        ROS_INFO("Speaking: %s", text.c_str());
    }

    void publishStatus(const std::string& status) {
        std_msgs::String msg;
        msg.data = status;
        dialogue_status_pub_.publish(msg);
    }

    ros::NodeHandle& nh_;
    State current_state_;
    std::string candidate_name_;
    std::string last_spoken_phrase_;
    std::vector<std::string> known_names_;
    bool is_terminated_;

    ros::Subscriber start_dialogue_sub_;
    ros::Subscriber stop_dialogue_sub_;
    ros::Subscriber voice_result_sub_;
    ros::Publisher tts_pub_;
    ros::Publisher start_listen_pub_;
    ros::Publisher name_result_pub_;
    ros::Publisher dialogue_status_pub_;
    ros::Timer timeout_timer_;
};

int main(int argc, char** argv) {
    setlocale(LC_ALL, "");
    ros::init(argc, argv, "name_dialogue_manager");
    ros::NodeHandle nh;
    NameDialogueManager manager(nh);
    ros::spin();
    return 0;
}