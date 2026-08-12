# -*- coding: utf-8 -*-
def load(p):
    with open(p, 'rb') as f:
        return f.read().decode('gbk')
def save(p, s):
    with open(p, 'wb') as f:
        f.write(s.encode('gbk'))

path = r'D:\CodexTalk\8_12\AI8H8K64U\Int\Motor.c'
mc = load(path)

old = '''void Motor_Jog(u8 dir)
{
    u8 buf[8];
    float spd, cur = 0.0f, target;

    if (dir == MOTOR_JOG_UP)
        printf("JOG d=1\\r\\n");
    else if (dir == MOTOR_JOG_DN)
        printf("JOG d=2\\r\\n");
    else
        printf("JOG d=0\\r\\n");

    if (dir == MOTOR_JOG_UP)
        spd = 10.0f;
    else if (dir == MOTOR_JOG_DN)
        spd = -10.0f;
    else
        spd = 0.0f;

    Motor_SetMode(MODE_VF_MANUAL);
    delay_ms(50);

    Motor_FloatToLittle(buf + 0, spd);
    Motor_WriteReg(REG_SPEED_CMD, 4, buf);
    delay_ms(50);

    /* \u76ee\u6807\u4f4d\u7f6e=\u5f53\u524d\u4f4d\u7f6e\u00b1360\u00b0\uff0c\u4fdd\u8bc1\u6309\u4f4f\u671f\u95f4\u6301\u7eed\u8f6c\uff08\u4e0d\u591f\u8fdc\u53ef\u8c03\u5927\uff09 */
    if (dir == MOTOR_JOG_UP || dir == MOTOR_JOG_DN)
    {
        Motor_GetPosition(&cur);
        target = (dir == MOTOR_JOG_UP) ? (cur + 360.0f) : (cur - 360.0f);
    }
    else
    {
        target = 0.0f;
    }

    Motor_FloatToLittle(buf + 0, spd);
    Motor_FloatToLittle(buf + 4, target);
    Motor_WriteReg(REG_TARGET, 8, buf);
    delay_ms(100);
    Motor_WriteReg(REG_TARGET, 8, buf);
}'''

new = '''void Motor_Jog(u8 dir)
{
    u8 buf[8];
    float spd, target;

    if (dir == MOTOR_JOG_UP)
        printf("JOG d=1\\r\\n");
    else if (dir == MOTOR_JOG_DN)
        printf("JOG d=2\\r\\n");
    else
        printf("JOG d=0\\r\\n");

    if (dir == MOTOR_JOG_UP)
        spd = 10.0f;
    else if (dir == MOTOR_JOG_DN)
        spd = -10.0f;
    else
        spd = 0.0f;

    /* \u76ee\u6807=\u56fa\u5b9a\u00b1360\u00b0\uff1a\u70b9\u52a8\u7eaf\u901f\u5ea6\u6a21\u5f0f\uff080x0C \u76ee\u6807\u4ec5\u4fdd\u9669\uff09\uff0c\u4e0d\u8bfb\u5f53\u524d\u4f4d\u7f6e\uff0c\u907f\u514d\u963b\u585e */
    if (dir == MOTOR_JOG_UP)
        target = 360.0f;
    else if (dir == MOTOR_JOG_DN)
        target = -360.0f;
    else
        target = 0.0f;

    Motor_SetMode(MODE_VF_MANUAL);
    delay_ms(20);

    Motor_FloatToLittle(buf + 0, spd);
    Motor_WriteReg(REG_SPEED_CMD, 4, buf);
    delay_ms(20);

    Motor_FloatToLittle(buf + 0, spd);
    Motor_FloatToLittle(buf + 4, target);
    Motor_WriteReg(REG_TARGET, 8, buf);
    delay_ms(50);
    Motor_WriteReg(REG_TARGET, 8, buf);
}'''

assert old in mc, 'old Motor_Jog not found'
mc = mc.replace(old, new)
save(path, mc)
print('PATCH OK')
