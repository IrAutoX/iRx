#ifndef VOICECHAT_H
#define VOICECHAT_H

void voicechat_init();
void voicechat_shutdown();
void voicechat_update();
void voicechat_set_ptt(bool active);
bool voicechat_is_ptt();
bool voicechat_is_initialized();
bool voicechat_is_speaking();
void voicechat_receive(int sender, const uchar *data, int len);
bool voicechat_is_remote_speaking(int cn);
void voicechat_render();

#endif