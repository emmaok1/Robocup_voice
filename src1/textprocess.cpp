#include "ros/ros.h"
#include "std_msgs/String.h"
#include <sstream>
ros::Publisher pub_res;
ros::Publisher pub_speak;
ros::Publisher pub_listen;
std_msgs::String msg_res;
std::vector<const char*> keywords;
std::vector<const char*> keywords_english;

int voice_flag = 0;

void initial_keywords() {
    keywords.push_back("张三");
    keywords.push_back("李四");
    keywords.push_back("王五");

}

void domsg(const std_msgs::StringConstPtr& msg_p){
    if (!voice_flag) {
        return;
    }
    std_msgs::String msg_tts;
    msg_tts.data = "请你重复你的名字";
    std_msgs::String tmpmsg;
    std::stringstream ss;
    ros::Duration du(2.2);
    std::string msg_front="你叫";
    std_msgs::String msg_listen;
    msg_listen.data = "startlisten";
    std::string data = msg_p->data;
    if (data.find("否") != data.npos || data.find("不是") != data.npos || data.find("不是的") != data.npos  ) {
        pub_speak.publish(msg_tts);
        pub_listen.publish(msg_listen);
    } 
    else if (data.find("是") != data.npos || data.find("是的") != data.npos) {
        pub_res.publish(msg_res);
    } 
    else {
        int length = keywords.size();
        for(int i = 0; i < length; i += 1) {
            if (data.find(keywords[i]) != data.npos) {
                msg_res.data=keywords[i];
                ss<<msg_front<<" "<<keywords[i];
            }
        }
        ss<<", 请问是吗";
        ros::Duration du_again(1.5);
        tmpmsg.data=ss.str();
        pub_speak.publish(tmpmsg);
        du_again.sleep();
        pub_listen.publish(msg_listen);
    }
}

void stop_callback(const std_msgs::String::ConstPtr& msg){
	if (msg->data=="stop"){
		voice_flag = 0;
        std_msgs::String msg_pass;
        msg_res.data = "";
        msg_pass.data = "pass";
        pub_res.publish(msg_pass);
	}
}

void reset_callback(const std_msgs::String::ConstPtr& msg) {
	if (msg->data=="reset") {
		voice_flag = 1;
	}
}

int main(int argc, char* argv[])
{	
    initial_keywords();
	setlocale(LC_ALL,"");
	ros::init(argc,argv,"textprocess");
	ros::NodeHandle nh;
    ros::Subscriber sub=nh.subscribe<std_msgs::String>("/get_listen_res",10,domsg);
    ros::Subscriber sub_reset=nh.subscribe<std_msgs::String>("/voice_reset",10,reset_callback);
    ros::Subscriber sub_stop=nh.subscribe<std_msgs::String>("/over_speak",10,stop_callback);
    pub_res=nh.advertise<std_msgs::String>("home_service_name_return",10);
    pub_speak=nh.advertise<std_msgs::String>("/xf_tts",10);
    pub_listen=nh.advertise<std_msgs::String>("/start_listen",10);
	ros::spin();
}