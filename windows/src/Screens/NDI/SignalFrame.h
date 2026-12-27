#pragma once
#include "Core/Models.h"
#include <QSize>
#include <memory>
#include <rhi/qrhi.h>
#include <vector>

namespace amvon {

/// One finished picture. Whoever still needs it holds on to it; the pool hands it out again after that.
struct SignalFrame {
    QSize size;
    bool hasAlpha = false;
    QRhiReadbackResult result;
    const uint8_t *data() const { return reinterpret_cast<const uint8_t *>(result.data.constData()); }
    int stride() const { return size.width() * 2; }
    static qsizetype bytes(const QSize &s, bool alpha) { return qsizetype(s.width()) * s.height() * (alpha ? 3 : 2); }
    bool isWhole() const { return result.data.size() >= bytes(size, hasAlpha); }
};
/// Turns pictures into frames, on the thread that draws them.
class SignalConverter {
public:
    /// `texture`: what was drawn. Of even width and, with a see-through part, even height.
    static std::unique_ptr<SignalConverter> make(QRhi *rhi, QRhiTexture *texture, NDISignal::Alpha alpha);
    /// Adds the work to a frame that is being drawn. The result is there once that frame has ended; nothing when the receivers' side is stuck.
    std::shared_ptr<SignalFrame> convert(QRhiCommandBuffer *commands);
private:
    SignalConverter() = default;
    QRhi *rhi = nullptr;
    QSize size;
    bool hasAlpha = false, isFilled = false;
    float settings[4]{};
    std::unique_ptr<QRhiTexture> out;
    std::unique_ptr<QRhiTextureRenderTarget> target;
    std::unique_ptr<QRhiRenderPassDescriptor> pass;
    std::unique_ptr<QRhiBuffer> corners, numbers;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiShaderResourceBindings> bindings;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline;
    std::vector<std::shared_ptr<SignalFrame>> pool;
};

} // namespace amvon
