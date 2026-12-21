#pragma once

#include "packets.hpp"

#include <cstdint>
#include <vector>

namespace board {

struct Stroke {
    std::uint16_t author = 0;
    std::uint32_t id = 0;
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t thickness = 2;
    std::vector<Point> points;
};

class BoardState {
public:
    bool AddChunk(const StrokeChunk& chunk) {
        if (chunk.author == 0 || chunk.strokeId == 0 || chunk.points.empty()) {
            return false;
        }
        if (IsErased(chunk.author, chunk.strokeId)) {
            return false;
        }

        for (Stroke& stroke : strokes_) {
            if (stroke.author == chunk.author && stroke.id == chunk.strokeId) {
                stroke.points.insert(stroke.points.end(), chunk.points.begin(), chunk.points.end());
                return true;
            }
        }

        Stroke stroke;
        stroke.author = chunk.author;
        stroke.id = chunk.strokeId;
        stroke.red = chunk.red;
        stroke.green = chunk.green;
        stroke.blue = chunk.blue;
        stroke.thickness = chunk.thickness == 0 ? 1 : chunk.thickness;
        stroke.points = chunk.points;
        strokes_.push_back(std::move(stroke));
        return true;
    }

    bool Erase(std::uint16_t author, std::uint32_t strokeId) {
        if (author == 0 || strokeId == 0) {
            return false;
        }
        erased_.push_back(StrokeKey{author, strokeId});
        for (auto it = strokes_.begin(); it != strokes_.end(); ++it) {
            if (it->author == author && it->id == strokeId) {
                strokes_.erase(it);
                return true;
            }
        }
        return false;
    }

    const std::vector<Stroke>& Strokes() const { return strokes_; }

    bool IsErased(std::uint16_t author, std::uint32_t strokeId) const {
        for (const StrokeKey& key : erased_) {
            if (key.author == author && key.id == strokeId) {
                return true;
            }
        }
        return false;
    }

private:
    struct StrokeKey {
        std::uint16_t author;
        std::uint32_t id;
    };

    std::vector<Stroke> strokes_;
    std::vector<StrokeKey> erased_;
};

}  // namespace board
