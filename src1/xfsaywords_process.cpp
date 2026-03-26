#include "ros/ros.h"
#include "std_msgs/String.h"
#include <sstream>
ros::Publisher pub_tts;
ros::Publisher pub_listen;
ros::Subscriber sub_stop;
ros::Publisher pub_reset;
int voice_flag = 0;
void domsg(const std_msgs::StringConstPtr& msg_p){
    std::string data = msg_p->data;
    std_msgs::String msg_listen;
    std_msgs::String msg_tts;
    std_msgs::String msg_reset;
    msg_reset.data = "reset";
    msg_listen.data = "startlisten";
    ros::Duration du(1.5);
    if (data.compare("ask_name_and_confirm") == 0) {

        msg_tts.data = "请问你叫什么名字";
        pub_tts.publish(msg_tts);
        //du.sleep();
        pub_reset.publish(msg_reset);
        pub_listen.publish(msg_listen);
    } 
    else{
        msg_tts.data = data;
        pub_tts.publish(msg_tts);       
    }
}

int main(int argc, char* argv[])
{	
	setlocale(LC_ALL,"");
	ros::init(argc,argv,"textprocess");
	ros::NodeHandle nh;
    ros::Subscriber sub=nh.subscribe<std_msgs::String>("/general_service_xfsaywords",10,domsg);
    pub_tts=nh.advertise<std_msgs::String>("/xf_tts",10);
	pub_reset=nh.advertise<std_msgs::String>("/voice_reset",10);
    pub_listen = nh.advertise<std_msgs::String>("/start_listen",10);
	ros::spin();
}