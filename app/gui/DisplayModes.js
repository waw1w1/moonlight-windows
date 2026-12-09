.pragma library

function frameRates(nativeRates, unlocked) {
    var rates = [30, 60]
    var fastest = Math.max.apply(null, nativeRates)
    if (unlocked || fastest >= 88) rates.push(90)
    if (unlocked || fastest >= 118) rates.push(120)
    for (var i = 0; i < nativeRates.length; ++i) {
        if (nativeRates[i] > 0 && rates.indexOf(nativeRates[i]) < 0) rates.push(nativeRates[i])
    }
    return rates
}

function afterLock(rates, fps) {
    var available = rates.filter(function(rate) { return rate <= fps })
    return available.length ? Math.max.apply(null, available) : Math.min.apply(null, rates)
}

function nativeOrientations(width, height) {
    if (width <= 0 || height <= 0) return []
    var longSide = Math.max(width, height)
    var shortSide = Math.min(width, height)
    if (longSide !== shortSide && longSide / shortSide < 1.3)
        return [[shortSide, longSide], [longSide, shortSide]]
    return [[longSide, shortSide]]
}

function resolutionLimit(displaySizes, decoderWidth) {
    var limit = decoderWidth >= 3840 ? 3840 : decoderWidth >= 1920 ? 1920 : decoderWidth >= 1280 ? 1280 : 0
    for (var i = 0; i < displaySizes.length; ++i) {
        var width = Math.max(displaySizes[i].width, displaySizes[i].height)
        var height = Math.min(displaySizes[i].width, displaySizes[i].height)
        if (width >= 3840 || height >= 2160) return 3840
        if (width >= 2560 || height >= 1440) limit = Math.max(limit, 2560)
        else if (width >= 1920 || height >= 1080) limit = Math.max(limit, 1920)
    }
    return limit
}

function supportsPreset(width, limit, saved) {
    return saved || !limit || width < 1920 || width <= limit
}

// Protocol-independent preference values kept by existing desktop profiles.
var codecValues = [0, 4, 2, 1]

function codecLabels() {
    return [qsTranslate("SettingsView", "Automatic (Recommended)"), qsTranslate("SettingsView", "Prefer AV1 (Experimental)"),
            qsTranslate("SettingsView", "Prefer HEVC"), qsTranslate("SettingsView", "Prefer H.264")]
}

function pacingLabels() {
    return [qsTranslate("SettingsView", "Prefer lowest latency"), qsTranslate("SettingsView", "Balanced"),
            qsTranslate("SettingsView", "Balanced with FPS limit"), qsTranslate("SettingsView", "Prefer smoothest video (may significantly increase latency)")]
}
