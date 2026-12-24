#include "SkyLookData.h"


namespace SkyLookDataPrivate
{
	struct FFloatKey
	{
		float Hour;
		float Value;
	};

	struct FColorKey
	{
		float Hour;
		FColor Srgb;
	};

	// Smart auto tangents ease between keys without overshooting them, so an intensity never dips
	// below zero between two zero keys.
	void SetKeys(FRichCurve& OutCurve, std::initializer_list<FFloatKey> InKeys)
	{
		OutCurve.Reset();
		for (const auto& Key : InKeys)
		{
			const auto Handle = OutCurve.AddKey(Key.Hour, Key.Value);
			OutCurve.SetKeyInterpMode(Handle, RCIM_Cubic, false);
			OutCurve.SetKeyTangentMode(Handle, RCTM_SmartAuto, false);
		}
		OutCurve.AutoSetTangents();
	}

	void SetKeys(FRuntimeFloatCurve& OutCurve, std::initializer_list<FFloatKey> InKeys)
	{
		SetKeys(*OutCurve.GetRichCurve(), InKeys);
	}

	// Colours are written in sRGB, as picked by eye, and stored linear.
	void SetKeys(FRuntimeCurveLinearColor& OutCurve, std::initializer_list<FColorKey> InKeys)
	{
		for (int32 Channel = 0; Channel < 4; ++Channel)
		{
			auto& Curve = OutCurve.ColorCurves[Channel];
			Curve.Reset();
			for (const auto& Key : InKeys)
			{
				const auto Linear = FLinearColor::FromSRGBColor(Key.Srgb);
				const auto Value = Channel == 0 ? Linear.R : Channel == 1 ? Linear.G : Channel == 2 ? Linear.B : 1.f;
				const auto Handle = Curve.AddKey(Key.Hour, Value);
				Curve.SetKeyInterpMode(Handle, RCIM_Cubic, false);
				Curve.SetKeyTangentMode(Handle, RCTM_SmartAuto, false);
			}
			Curve.AutoSetTangents();
		}
	}

	struct FWeatherLookKeys
	{
		float CloudCover;
		float WindSpeed;
		float LightScale;
		float Desaturation;
		float FogScale;
		float FogPaleness;
		float RainAmount;
		float LightningPerMinute;
		float SnowAmount = 0.f;
	};

	void AddWeather(TMap<EWeatherType, FWeatherLook>& OutLooks, EWeatherType InType, const FWeatherLookKeys& InKeys)
	{
		auto& Weather = OutLooks.Add(InType);
		Weather.CloudCover = InKeys.CloudCover;
		Weather.WindSpeed = InKeys.WindSpeed;
		Weather.LightScale = InKeys.LightScale;
		Weather.Desaturation = InKeys.Desaturation;
		Weather.FogScale = InKeys.FogScale;
		Weather.FogPaleness = InKeys.FogPaleness;
		Weather.RainAmount = InKeys.RainAmount;
		Weather.LightningPerMinute = InKeys.LightningPerMinute;
		Weather.SnowAmount = InKeys.SnowAmount;
	}

	FLinearColor Grey(const FLinearColor& InColor, float InAmount)
	{
		const auto Luminance = InColor.GetLuminance();
		return FMath::Lerp(InColor, FLinearColor(Luminance, Luminance, Luminance, InColor.A), FMath::Clamp(InAmount, 0.f, 1.f));
	}

	float Read(const FRuntimeFloatCurve& InCurve, float InHour)
	{
		return InCurve.GetRichCurveConst()->Eval(InHour);
	}

	FLinearColor Read(const FRuntimeCurveLinearColor& InCurve, float InHour)
	{
		return InCurve.GetLinearColorValue(InHour);
	}
}


USkyLookData::USkyLookData()
{
	using namespace SkyLookDataPrivate;

	// Solar hours: 6 sunrise, 12 noon, 18 sunset, 0 / 24 the middle of the night.
	SetKeys(SunColor, {
		{0.f, FColor(255, 150, 110)}, {5.6f, FColor(255, 150, 110)}, {6.5f, FColor(255, 186, 140)},
		{8.f, FColor(255, 224, 194)}, {12.f, FColor(255, 240, 220)}, {16.f, FColor(255, 228, 196)},
		{17.4f, FColor(255, 184, 136)}, {18.2f, FColor(255, 136, 112)}, {24.f, FColor(255, 150, 110)}});
	SetKeys(SunIntensity, {
		{0.f, 0.f}, {5.7f, 0.f}, {6.4f, 1.8f}, {7.6f, 6.f}, {12.f, 8.f}, {16.4f, 6.f}, {17.6f, 1.8f}, {18.3f, 0.f}, {24.f, 0.f}});

	SetKeys(MoonColor, {{0.f, FColor(168, 188, 255)}, {24.f, FColor(168, 188, 255)}});
	SetKeys(MoonIntensity, {
		{0.f, 0.6f}, {4.8f, 0.6f}, {6.1f, 0.f}, {17.9f, 0.f}, {19.2f, 0.6f}, {24.f, 0.6f}});

	SetKeys(SkyLightColor, {
		{0.f, FColor(110, 130, 205)}, {4.8f, FColor(120, 136, 200)}, {6.f, FColor(255, 200, 186)},
		{8.f, FColor(255, 245, 238)}, {12.f, FColor(255, 255, 255)}, {16.f, FColor(255, 244, 232)},
		{18.f, FColor(255, 186, 190)}, {19.2f, FColor(120, 130, 205)}, {24.f, FColor(110, 130, 205)}});
	SetKeys(SkyLightIntensity, {
		{0.f, 0.22f}, {4.8f, 0.24f}, {6.f, 0.6f}, {8.f, 1.f}, {16.f, 1.f}, {18.f, 0.65f}, {19.3f, 0.24f}, {24.f, 0.22f}});

	SetKeys(ZenithColor, {
		{0.f, FColor(10, 14, 40)}, {4.8f, FColor(24, 32, 74)}, {6.f, FColor(118, 146, 206)},
		{8.f, FColor(108, 168, 228)}, {12.f, FColor(104, 170, 232)}, {16.f, FColor(110, 164, 222)},
		{18.f, FColor(108, 104, 176)}, {19.2f, FColor(26, 30, 72)}, {24.f, FColor(10, 14, 40)}});
	SetKeys(HorizonColor, {
		{0.f, FColor(28, 36, 74)}, {4.8f, FColor(60, 60, 108)}, {6.f, FColor(255, 188, 158)},
		{8.f, FColor(224, 226, 230)}, {12.f, FColor(204, 226, 240)}, {16.f, FColor(226, 222, 214)},
		{18.f, FColor(255, 158, 146)}, {19.2f, FColor(64, 58, 108)}, {24.f, FColor(28, 36, 74)}});
	SetKeys(HazeColor, {
		{0.f, FColor(34, 42, 78)}, {4.8f, FColor(64, 66, 108)}, {6.f, FColor(238, 204, 190)},
		{8.f, FColor(226, 218, 204)}, {12.f, FColor(222, 216, 200)}, {16.f, FColor(228, 214, 196)},
		{18.f, FColor(234, 178, 168)}, {19.2f, FColor(66, 62, 106)}, {24.f, FColor(34, 42, 78)}});
	// The daytime bands are the ones D15 tuned on M_PP_Toon (shadow 173,170,206; lit 255,252,243).
	// At night only a little blue, at the brightness of a deep one: the bands colour everything, and grey stone
	// must stay grey. The sky, the haze and the moon keep their blue.
	SetKeys(ShadowTint, {
		{0.f, FColor(33, 38, 56)}, {4.8f, FColor(52, 54, 78)}, {6.f, FColor(186, 158, 200)},
		{8.f, FColor(172, 170, 208)}, {12.f, FColor(166, 172, 212)}, {16.f, FColor(178, 166, 204)},
		{18.f, FColor(202, 148, 174)}, {19.2f, FColor(66, 60, 88)}, {24.f, FColor(33, 38, 56)}});
	SetKeys(LitTint, {
		{0.f, FColor(52, 57, 80)}, {4.8f, FColor(58, 61, 86)}, {6.f, FColor(255, 206, 180)},
		{7.5f, FColor(255, 238, 220)}, {12.f, FColor(255, 252, 243)}, {16.5f, FColor(255, 240, 222)},
		{17.8f, FColor(255, 204, 172)}, {18.4f, FColor(222, 150, 150)}, {19.3f, FColor(70, 72, 100)},
		{24.f, FColor(52, 57, 80)}});

	// Morning mist, a clear afternoon, a thin night haze.
	SetKeys(FogDensity, {
		{0.f, 0.016f}, {5.f, 0.026f}, {6.5f, 0.034f}, {9.f, 0.022f}, {12.f, 0.02f}, {18.f, 0.022f}, {24.f, 0.016f}});

	// Brighter at night so the moonlit farm still reads, but not so much that night looks like day.
	SetKeys(ExposureBias, {
		{0.f, 1.8f}, {4.8f, 1.8f}, {6.f, 0.6f}, {8.f, 0.f}, {16.f, 0.f}, {18.f, 0.6f}, {19.3f, 1.8f}, {24.f, 1.8f}});

	// Cover, wind, light, grey, fog, pale fog, rain, lightning per minute, snowfall.
	AddWeather(WeatherLooks, EWeatherType::Clear, {0.2f, 0.8f, 1.f, 0.f, 1.f, 0.f, 0.f, 0.f});
	AddWeather(WeatherLooks, EWeatherType::Cloudy, {0.6f, 1.2f, 0.7f, 0.25f, 1.3f, 0.2f, 0.f, 0.f});
	AddWeather(WeatherLooks, EWeatherType::Rain, {0.85f, 1.8f, 0.45f, 0.5f, 2.f, 0.45f, 0.6f, 0.f});
	AddWeather(WeatherLooks, EWeatherType::Storm, {0.95f, 3.f, 0.3f, 0.6f, 2.4f, 0.5f, 1.f, 4.f});
	AddWeather(WeatherLooks, EWeatherType::Snow, {0.85f, 1.f, 0.65f, 0.4f, 1.8f, 0.6f, 0.f, 0.f, 1.f});
}

FWeatherLook USkyLookData::GetWeatherLook(EWeatherType InType) const
{
	const auto* Found = WeatherLooks.Find(InType);
	return Found ? *Found : FWeatherLook();
}

FWeatherLook USkyLookData::GetWeatherLook(const FWeatherNow& InWeather) const
{
	const auto LookFor = [this, &InWeather](EWeatherType InType)
	{
		auto TypeLook = GetWeatherLook(InType);
		if (InType == EWeatherType::Clear) TypeLook.CloudCover *= InWeather.Cloudiness;
		return TypeLook;
	};
	const auto From = LookFor(InWeather.From);
	const auto To = LookFor(InWeather.To);
	const auto Blend = FMath::Clamp(InWeather.Blend, 0.f, 1.f);

	FWeatherLook Look;
	Look.CloudCover = FMath::Lerp(From.CloudCover, To.CloudCover, Blend);
	Look.WindSpeed = FMath::Lerp(From.WindSpeed, To.WindSpeed, Blend);
	Look.LightScale = FMath::Lerp(From.LightScale, To.LightScale, Blend);
	Look.Desaturation = FMath::Lerp(From.Desaturation, To.Desaturation, Blend);
	Look.FogScale = FMath::Lerp(From.FogScale, To.FogScale, Blend);
	Look.FogPaleness = FMath::Lerp(From.FogPaleness, To.FogPaleness, Blend);
	Look.RainAmount = FMath::Lerp(From.RainAmount, To.RainAmount, Blend);
	Look.SnowAmount = FMath::Lerp(From.SnowAmount, To.SnowAmount, Blend);
	Look.LightningPerMinute = FMath::Lerp(From.LightningPerMinute, To.LightningPerMinute, Blend);
	return Look;
}

void USkyLookData::ApplyWeather(FSkyLookSample& InOutLook, const FWeatherLook& InWeather)
{
	using namespace SkyLookDataPrivate;

	const auto Overcast = 1.f - FMath::Clamp(InWeather.LightScale, 0.f, 1.f);
	InOutLook.SunIntensity *= InWeather.LightScale;
	InOutLook.MoonIntensity *= InWeather.LightScale;
	// The sky still glows under cloud: ambient light drops much less than the sun.
	InOutLook.SkyLightIntensity *= FMath::Lerp(1.f, InWeather.LightScale, 0.4f);

	const auto Desaturation = InWeather.Desaturation;
	InOutLook.SunColor = Grey(InOutLook.SunColor, Desaturation);
	InOutLook.SkyLightColor = Grey(InOutLook.SkyLightColor, Desaturation);
	InOutLook.ZenithColor = Grey(InOutLook.ZenithColor, Desaturation);
	InOutLook.HorizonColor = Grey(InOutLook.HorizonColor, FMath::Max(Desaturation, InWeather.FogPaleness));
	InOutLook.HazeColor = Grey(InOutLook.HazeColor, FMath::Max(Desaturation, InWeather.FogPaleness));
	InOutLook.LitTint = Grey(InOutLook.LitTint, Desaturation);
	InOutLook.ShadowTint = Grey(InOutLook.ShadowTint, Desaturation);

	// Overcast light is soft: the shadow band moves towards the lit band, and both dim a little.
	InOutLook.ShadowTint = FMath::Lerp(InOutLook.ShadowTint, InOutLook.LitTint * 0.85f, 0.5f * Overcast);
	InOutLook.LitTint *= FMath::Lerp(1.f, 0.85f, Overcast);
	InOutLook.LitTint.A = InOutLook.ShadowTint.A = 1.f;

	InOutLook.FogDensity *= InWeather.FogScale;
}

FSkyLookSample USkyLookData::Sample(const FSkyTime& InTime) const
{
	auto Look = SampleCurves(InTime.SolarHour);

	// The moon rises and sets on its own timetable (it trails the sun by its phase), so the curve only
	// says how strong night light may be; the moon must also be up to give it.
	const auto MoonUp = FMath::SmoothStep(-2.f, 6.f, InTime.MoonElevation);
	const auto Phase = FMath::Lerp(NewMoonLight, 1.f, InTime.MoonIllumination);
	Look.MoonIntensity *= Phase * MoonUp;

	const auto Night = SkyMath::GetNightAmount(InTime);
	const auto Moonlit = InTime.MoonIllumination * MoonUp;
	const auto NightDimming = FMath::Lerp(1.f, FMath::Lerp(NewMoonAmbient, 1.f, Moonlit), Night);
	Look.SkyLightIntensity *= NightDimming;
	Look.LitTint *= NightDimming;
	Look.ShadowTint *= NightDimming;
	Look.LitTint.A = 1.f;
	Look.ShadowTint.A = 1.f;
	return Look;
}

FSkyLookSample USkyLookData::SampleCurves(float InSolarHour) const
{
	using namespace SkyLookDataPrivate;

	const auto Hour = FMath::Clamp(InSolarHour, 0.f, 24.f);
	FSkyLookSample Look;
	Look.SunColor = Read(SunColor, Hour);
	Look.SunIntensity = FMath::Max(0.f, Read(SunIntensity, Hour));
	Look.MoonColor = Read(MoonColor, Hour);
	Look.MoonIntensity = FMath::Max(0.f, Read(MoonIntensity, Hour));
	Look.SkyLightColor = Read(SkyLightColor, Hour);
	Look.SkyLightIntensity = FMath::Max(0.f, Read(SkyLightIntensity, Hour));
	Look.ZenithColor = Read(ZenithColor, Hour);
	Look.HorizonColor = Read(HorizonColor, Hour);
	Look.HazeColor = Read(HazeColor, Hour);
	Look.ShadowTint = Read(ShadowTint, Hour);
	Look.LitTint = Read(LitTint, Hour);
	Look.FogDensity = FMath::Max(0.f, Read(FogDensity, Hour));
	Look.ExposureBias = Read(ExposureBias, Hour);
	return Look;
}
