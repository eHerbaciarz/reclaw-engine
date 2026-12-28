#pragma once

// Falling death in CLAW.EXE 1.4.5.4. The death counter and the sprite
// position are separate: crossing the viewport does not end the fall.
class ClawDeathFall
{
public:
    static constexpr unsigned HoldMs = 750; // ObjectV.TimeDelay, 0x418bd0

    int Advance(unsigned ms)
    {
        if (!ms || Finished()) return 0;
        if (ms < m_Delay)
        {
            m_Delay -= ms;
            return 0;
        }
        // The entire logic step runs when TimeDelay expires (0x4ca0f0).
        m_Delay = 0;
        const double dt = ms * 0.001;
        const double gravity = 2250.0;
        const double distance = (m_Speed + 0.5 * gravity * dt) * dt;
        m_Speed += gravity * dt;
        if (m_Speed > 1000.0) m_Speed = 1000.0;

        // 0x41d670 reads the movement twice, sharing one fractional carry.
        const int pixels = ReadPixels(distance);
        m_Counter += ReadPixels(distance) + 1;
        return pixels;
    }

    bool Finished() const { return m_Counter > 800; }

private:
    int ReadPixels(double distance)
    {
        m_Carry += distance - static_cast<int>(distance);
        const int pixels = static_cast<int>(distance + m_Carry);
        m_Carry -= static_cast<int>(m_Carry);
        return pixels;
    }

    unsigned m_Delay = HoldMs;
    double m_Speed = 0;
    double m_Carry = 0;
    int m_Counter = 0;
};
