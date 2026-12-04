#pragma once
// Wonder effect: an 11-step show routine (chases, background fades, brightness ramps, final sparkle).
// Ported from the legacy Wonder effect (setUpElka). Platform-free.
#include <cstdint>
#include <memory>
#include <vector>

#include "effect.h"

namespace core
{
namespace strip
{

inline const ParamDesc kWonderParams[] = {
    {"chases", "Chase lights", 1, 5, 5},
    {"chaseSpeed", "Chase speed (LEDs/frame)", 1, 20, 3},
    {"sparks", "Max sparks", 1, 60, 40},
    {"sparking", "Spark chance", 0, 255, 240},
};

constexpr uint8_t kWonderParamCount = static_cast<uint8_t>(sizeof(kWonderParams) / sizeof(kWonderParams[0]));

class WonderEffect : public Effect
{
public:
    static constexpr int FRAMES_PER_STEP = 20;
    static constexpr int ANIMATION_LENGTH = 4; // spark fade frames
    static constexpr int MIN_BRIGHTNESS = 2;
    static constexpr int DEFAULT_BRIGHTNESS = 255;
    static constexpr int MAX_PARALLEL_STEPS = 3;
    static constexpr int TOTAL_STEPS = 11;
    static constexpr int MAX_CHASES = 5;

    WonderEffect(uint16_t length, const int32_t *p)
        : _numChases(p[0]), _chaseSpeed(p[1]), _sparkCount(static_cast<size_t>(p[2])),
          _sparking(static_cast<uint8_t>(p[3])), _sparks(_sparkCount, 0), _sparkProgress(_sparkCount, 0)
    {
        (void)length;
        setUpSteps();
        setStep(0);
    }

    int currentStep() const { return _currentStep; }

    void render(Rgb *frame, uint16_t length, Rng &rng) override
    {
        for (uint16_t i = 0; i < length; i++)
            frame[i] = dim(_bgColor, _brightness);
        processLights(frame, length, rng);
        processSteps();
    }

private:
    enum class StepKind : uint8_t
    {
        None,
        ChaseUp,
        ChaseDown,
        IncreaseBrightness,
        DecreaseBrightness,
        Sparkle,
        Background
    };

    struct Step
    {
        StepKind kind = StepKind::None;
        Rgb color1{0, 0, 0};
        Rgb color2{0, 0, 0};
        int start = 0;
        int finish = 0;
    };

    struct Chase
    {
        bool active = false;
        int y = -1;
    };

    static Step kindOnly(StepKind k)
    {
        Step s;
        s.kind = k;
        return s;
    }
    static Step ramp(StepKind k, int a, int b)
    {
        Step s;
        s.kind = k;
        s.start = a;
        s.finish = b;
        return s;
    }
    static Step bg(Rgb a, Rgb b)
    {
        Step s;
        s.kind = StepKind::Background;
        s.color1 = a;
        s.color2 = b;
        return s;
    }

    void setUpSteps()
    {
        const Step chase1 = kindOnly(StepKind::ChaseUp);
        const Step bright1 = ramp(StepKind::IncreaseBrightness, 0, 32);
        const Step bright2 = ramp(StepKind::IncreaseBrightness, 32, 255);
        const Step bright4 = ramp(StepKind::IncreaseBrightness, 100, 255);
        const Step dark1 = ramp(StepKind::DecreaseBrightness, 255, 32);
        const Step dark3 = ramp(StepKind::DecreaseBrightness, 32, 7);
        const Step dark4 = ramp(StepKind::DecreaseBrightness, 255, 100);
        const Step sparkling = kindOnly(StepKind::Sparkle);

        _steps[0][0] = chase1;
        _steps[0][1] = bg(BLACK, BLACK);
        _steps[1][0] = chase1;
        _steps[2][0] = chase1;
        _steps[2][1] = bright1;
        _steps[2][2] = bg(BLACK, LAWN_GREEN);
        _steps[3][0] = bright2;
        _steps[4][0] = bg(LAWN_GREEN, BLUE);
        _steps[5][0] = dark4;
        _steps[6][0] = bg(BLUE, RED);
        _steps[6][1] = bright4;
        _steps[7][1] = dark4;
        _steps[8][0] = bg(RED, YELLOW);
        _steps[8][1] = dark1;
        _steps[9][0] = bg(YELLOW, WHITE);
        _steps[9][1] = dark3;
        _steps[10][0] = sparkling;

        _chaseColor[0] = Rgb{200, 0, 0};
        _chaseColor[1] = Rgb{0, 200, 0};
        _chaseColor[2] = Rgb{0, 0, 200};
        _chaseColor[3] = Rgb{0, 100, 150};
        _chaseColor[4] = Rgb{150, 0, 200};
    }

    bool hasKind(StepKind k) const
    {
        for (int i = 0; i < MAX_PARALLEL_STEPS; i++)
            if (_steps[_currentStep][i].kind == k)
                return true;
        return false;
    }

    int chaseGap(uint16_t length) const
    {
        int g = static_cast<int>(length) / _numChases;
        return g < 1 ? 1 : g;
    }

    void processLights(Rgb *frame, uint16_t length, Rng &rng)
    {
        effectBrightness();
        effectBackground();
        effectChase(frame, length);
        effectSparks(frame, length, rng);
    }

    void effectBackground()
    {
        for (int i = 0; i < MAX_PARALLEL_STEPS; i++)
        {
            const Step &s = _steps[_currentStep][i];
            if (s.kind == StepKind::Background)
            {
                float progress = static_cast<float>(_progress + 1) / static_cast<float>(FRAMES_PER_STEP);
                progress = progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
                _bgColor = blend(s.color1, s.color2, progress);
                break;
            }
        }
    }

    void effectBrightness()
    {
        for (int i = 0; i < MAX_PARALLEL_STEPS; i++)
        {
            const Step &s = _steps[_currentStep][i];
            if (s.kind == StepKind::IncreaseBrightness || s.kind == StepKind::DecreaseBrightness)
            {
                float b = static_cast<float>(s.start) + static_cast<float>(s.finish - s.start) *
                                                            static_cast<float>(_progress + 1) /
                                                            static_cast<float>(FRAMES_PER_STEP);
                int v = static_cast<int>(b);
                _brightness = static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
                break;
            }
        }
    }

    void newSpark(uint16_t length, Rng &rng)
    {
        uint16_t y = rng.random16(length);
        for (size_t i = 0; i < _sparks.size(); i++)
        {
            if (_sparkProgress[i] == 0)
            // cppcheck-suppress useStlAlgorithm
            {
                _sparks[i] = y;
                _sparkProgress[i] = ANIMATION_LENGTH + 1;
                return;
            }
        }
    }

    void effectSparks(Rgb *frame, uint16_t length, Rng &rng)
    {
        for (size_t i = 0; i < _sparks.size(); i++)
        {
            if (_sparkProgress[i] > 0)
            {
                _sparkProgress[i]--;
                if (_sparks[i] < length)
                    frame[_sparks[i]] = grey(static_cast<uint8_t>(
                        MIN_BRIGHTNESS + _sparkProgress[i] * (DEFAULT_BRIGHTNESS - MIN_BRIGHTNESS) / ANIMATION_LENGTH));
            }
        }
        if (length > 0 && hasKind(StepKind::Sparkle) && rng.random8() < _sparking)
            newSpark(length, rng);
    }

    void effectChase(Rgb *frame, uint16_t length)
    {
        const bool isChaseActive = hasKind(StepKind::ChaseUp) || hasKind(StepKind::ChaseDown);
        const int len = length;
        int minY = len;
        int maxY = -1;
        for (int i = 0; i < _numChases; i++)
        {
            if (_chases[i].active)
            {
                int y = _chases[i].y;
                if (minY > y)
                    minY = y;
                if (maxY < y)
                    maxY = y;
                if (y >= 0 && y < len)
                    frame[y] = _chaseColor[i];
                _chases[i].y += _chaseUp ? _chaseSpeed : -_chaseSpeed;
                if ((_chaseUp && _chases[i].y > len) || (!_chaseUp && _chases[i].y < 0))
                    _chases[i].active = false;
            }
        }
        if (isChaseActive)
        {
            const int gap = chaseGap(length);
            // Legacy precedence: (up && minY >= ...) || (!up && maxY <= ...)
            if ((_chaseUp && minY >= gap - _chaseSpeed) || (!_chaseUp && maxY <= len - gap - 1 + _chaseSpeed))
            {
                for (int i = 0; i < _numChases; i++)
                {
                    if (!_chases[i].active)
                    {
                        _chases[i].active = true;
                        _chases[i].y = _chaseUp ? 0 : len - 1;
                        break;
                    }
                }
            }
        }
    }

    void processSteps()
    {
        _progress++;
        if (_progress >= FRAMES_PER_STEP)
        {
            _progress = 0;
            _currentStep++;
            if (_currentStep >= TOTAL_STEPS)
                _currentStep = TOTAL_STEPS - 1; // play the last one forever
            setStep(_currentStep);
        }
    }

    void setStep(int step)
    {
        _progress = 0;
        _currentStep = step >= TOTAL_STEPS ? TOTAL_STEPS - 1 : step;
        for (int i = 0; i < MAX_PARALLEL_STEPS; i++)
        {
            if (_steps[_currentStep][i].kind == StepKind::ChaseUp)
                _chaseUp = true;
            else if (_steps[_currentStep][i].kind == StepKind::ChaseDown)
                _chaseUp = false;
        }
    }

    int _numChases;
    int _chaseSpeed;
    size_t _sparkCount;
    uint8_t _sparking;
    std::vector<uint16_t> _sparks;
    std::vector<uint8_t> _sparkProgress;
    Step _steps[TOTAL_STEPS][MAX_PARALLEL_STEPS];
    Rgb _chaseColor[MAX_CHASES];
    Chase _chases[MAX_CHASES];
    bool _chaseUp = true;
    int _currentStep = 0;
    int _progress = 0;
    uint8_t _brightness = DEFAULT_BRIGHTNESS;
    Rgb _bgColor{0, 0, 0};
};

inline std::unique_ptr<Effect> createWonder(uint16_t length, const int32_t *params)
{
    return std::unique_ptr<Effect>(new WonderEffect(length, params));
}

} // namespace strip
} // namespace core
