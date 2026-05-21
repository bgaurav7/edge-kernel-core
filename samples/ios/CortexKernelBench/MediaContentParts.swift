import Foundation
import CortexKernelCore

/// Builds `ContentPart` values with base64 `data` + `mimeType` for on-device inference
/// (no in-kernel URL download).
enum MediaContentParts {

    static func fromText(_ text: String) -> ContentPart {
        ContentPart(type: .text, text: text)
    }

    static func fromImageBytes(_ bytes: Data, mimeType: String = "image/jpeg") -> ContentPart {
        ContentPart(
            type: .image,
            text: nil,
            data: bytes.base64EncodedString(),
            mimeType: mimeType
        )
    }

    static func fromAudioBytes(_ bytes: Data, mimeType: String = "audio/wav") -> ContentPart {
        ContentPart(
            type: .audio,
            text: nil,
            data: bytes.base64EncodedString(),
            mimeType: mimeType
        )
    }

    static func fromImageFile(_ path: String, mimeType: String = "image/jpeg") -> ContentPart {
        let url = URL(fileURLWithPath: path)
        return fromImageBytes((try? Data(contentsOf: url)) ?? Data(), mimeType: mimeType)
    }

    static func fromAudioFile(_ path: String, mimeType: String = "audio/wav") -> ContentPart {
        let url = URL(fileURLWithPath: path)
        return fromAudioBytes((try? Data(contentsOf: url)) ?? Data(), mimeType: mimeType)
    }
}
