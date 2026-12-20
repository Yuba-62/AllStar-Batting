#include "Rendering/ObjModel.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

namespace
{
    // 2DのUV座標。OBJのvt行を読み込むために使う
    struct Vec2
    {
        // テクスチャの横方向座標
        float u = 0.0f;

        // テクスチャの縦方向座標
        float v = 0.0f;
    };

    // Vector3の長さを求める。法線や接線を正規化する時に使う
    float Length(const Vector3& value)
    {
        return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
    }

    Vector3 NormalizeOrFallback(const Vector3& value, const Vector3& fallback)
    {
        const float length = Length(value);
        if (length <= 0.00001f)
        {
            return fallback;
        }
        return value / length;
    }

    Vector3 SelectLongestLocalAxisDirection(const Vector3& localSize)
    {
        if (localSize.y >= localSize.x && localSize.y >= localSize.z)
        {
            return { 0.0f, 1.0f, 0.0f };
        }
        if (localSize.z >= localSize.x && localSize.z >= localSize.y)
        {
            return { 0.0f, 0.0f, 1.0f };
        }
        return { 1.0f, 0.0f, 0.0f };
    }

    // OBJの1始まり番号を、C++配列で使う0始まり番号へ変換する。不正なら-1を返す
    int ToZeroBasedIndex(int objIndex, size_t count)
    {
        const int zeroBased = objIndex - 1;
        if (zeroBased < 0 || zeroBased >= static_cast<int>(count))
        {
            return -1;
        }
        return zeroBased;
    }

    // パスの最後の区切り位置を返す。Windowsの\とOBJで使われがちな/の両方に対応する
    size_t FindLastSeparator(const std::string& path)
    {
        return path.find_last_of("\\/");
    }

    // Binary FBXのノード情報。必要なノードを探すために名前と子ノード範囲だけ保持する
    struct FbxNode
    {
        std::string name;
        size_t propertyStart = 0;
        size_t propertyEnd = 0;
        size_t childrenStart = 0;
        size_t endOffset = 0;
    };

    // Binary FBXから取り出したメッシュデータ
    struct FbxMeshData
    {
        std::vector<Vector3> positions;
        // FBX内の頂点ごとの表示色。Baseball_02のように「球本体」と「縫い目」が別Geometryの場合、
        std::vector<Vector3> positionColors;
        std::vector<int> polygonIndices;
        std::vector<Vector3> normals;
        std::string normalMapping;
        std::string normalReference;
        std::vector<Vec2> uvs;
        std::vector<int> uvIndices;
        std::string uvMapping;
        std::string uvReference;
        Vector3 materialColor = { 1.0f, 1.0f, 1.0f };
        bool hasMaterialColor = false;
        size_t currentPositionBase = 0;
        size_t currentUvBase = 0;
    };

    template <typename T>
    T ReadBinaryValue(const std::vector<unsigned char>& bytes, size_t& offset)
    {
        T value = {};
        if (offset + sizeof(T) <= bytes.size())
        {
            std::memcpy(&value, bytes.data() + offset, sizeof(T));
        }
        offset += sizeof(T);
        return value;
    }

    // Binary FBXの文字列プロパティを読む
    std::string ReadFbxStringProperty(const std::vector<unsigned char>& bytes, size_t& offset)
    {
        const uint32_t length = ReadBinaryValue<uint32_t>(bytes, offset);
        if (offset + length > bytes.size())
        {
            offset = bytes.size();
            return {};
        }

        std::string value(reinterpret_cast<const char*>(bytes.data() + offset), length);
        offset += length;
        return value;
    }

    // FBX配列プロパティのヘッダー
    struct FbxArrayHeader
    {
        uint32_t count = 0;
        uint32_t encoding = 0;
        uint32_t byteLength = 0;
    };

    FbxArrayHeader ReadFbxArrayHeader(const std::vector<unsigned char>& bytes, size_t& offset)
    {
        FbxArrayHeader header = {};
        header.count = ReadBinaryValue<uint32_t>(bytes, offset);
        header.encoding = ReadBinaryValue<uint32_t>(bytes, offset);
        header.byteLength = ReadBinaryValue<uint32_t>(bytes, offset);
        return header;
    }

    // FBXの圧縮配列はzlib形式で入っているため、外部SDKなしでFBXを読むために使う
    class DeflateBitReader
    {
    public:
        DeflateBitReader(const unsigned char* data, size_t size)
            : m_data(data), m_size(size)
        {
        }

        bool ReadBits(int bitCount, uint32_t& value)
        {
            value = 0;
            for (int bitIndex = 0; bitIndex < bitCount; ++bitIndex)
            {
                if (m_byteOffset >= m_size)
                {
                    return false;
                }

                const uint32_t bit = (m_data[m_byteOffset] >> m_bitOffset) & 1u;
                value |= bit << bitIndex;

                ++m_bitOffset;
                if (m_bitOffset == 8)
                {
                    m_bitOffset = 0;
                    ++m_byteOffset;
                }
            }
            return true;
        }

        void AlignToByte()
        {
            if (m_bitOffset != 0)
            {
                m_bitOffset = 0;
                ++m_byteOffset;
            }
        }

        size_t GetByteOffset() const
        {
            return m_byteOffset;
        }

        bool ReadBytes(size_t byteCount, std::vector<unsigned char>& output)
        {
            if (m_bitOffset != 0 || m_byteOffset + byteCount > m_size)
            {
                return false;
            }

            output.insert(output.end(), m_data + m_byteOffset, m_data + m_byteOffset + byteCount);
            m_byteOffset += byteCount;
            return true;
        }

    private:
        const unsigned char* m_data = nullptr;
        size_t m_size = 0;
        size_t m_byteOffset = 0;
        int m_bitOffset = 0;
    };

    struct DeflateHuffmanTable
    {
        std::vector<int> lengths;

        std::vector<uint32_t> codes;

        int maxLength = 0;
    };

    uint32_t ReverseBits(uint32_t value, int bitCount)
    {
        uint32_t reversed = 0;
        for (int i = 0; i < bitCount; ++i)
        {
            reversed = (reversed << 1) | (value & 1u);
            value >>= 1;
        }
        return reversed;
    }

    bool BuildHuffmanTable(const std::vector<int>& lengths, DeflateHuffmanTable& table)
    {
        table.lengths = lengths;
        table.codes.assign(lengths.size(), 0);
        table.maxLength = 0;

        for (int length : lengths)
        {
            table.maxLength = std::max(table.maxLength, length);
        }

        if (table.maxLength <= 0)
        {
            return false;
        }

        std::vector<int> blCount(table.maxLength + 1, 0);
        for (int length : lengths)
        {
            if (length < 0 || length > table.maxLength)
            {
                return false;
            }
            if (length > 0)
            {
                ++blCount[length];
            }
        }

        std::vector<uint32_t> nextCode(table.maxLength + 1, 0);
        uint32_t code = 0;
        for (int bits = 1; bits <= table.maxLength; ++bits)
        {
            code = (code + static_cast<uint32_t>(blCount[bits - 1])) << 1;
            nextCode[bits] = code;
        }

        for (size_t symbol = 0; symbol < lengths.size(); ++symbol)
        {
            const int length = lengths[symbol];
            if (length == 0)
            {
                continue;
            }

            table.codes[symbol] = ReverseBits(nextCode[length], length);
            ++nextCode[length];
        }

        return true;
    }

    bool DecodeHuffmanSymbol(DeflateBitReader& reader, const DeflateHuffmanTable& table, int& symbol)
    {
        uint32_t code = 0;
        for (int length = 1; length <= table.maxLength; ++length)
        {
            uint32_t bit = 0;
            if (!reader.ReadBits(1, bit))
            {
                return false;
            }

            code |= bit << (length - 1);

            for (size_t candidate = 0; candidate < table.lengths.size(); ++candidate)
            {
                if (table.lengths[candidate] == length && table.codes[candidate] == code)
                {
                    symbol = static_cast<int>(candidate);
                    return true;
                }
            }
        }

        return false;
    }

    bool BuildFixedHuffmanTables(DeflateHuffmanTable& literalLengthTable, DeflateHuffmanTable& distanceTable)
    {
        std::vector<int> literalLengths(288, 0);
        for (int i = 0; i <= 143; ++i) literalLengths[i] = 8;
        for (int i = 144; i <= 255; ++i) literalLengths[i] = 9;
        for (int i = 256; i <= 279; ++i) literalLengths[i] = 7;
        for (int i = 280; i <= 287; ++i) literalLengths[i] = 8;

        std::vector<int> distanceLengths(32, 5);
        return BuildHuffmanTable(literalLengths, literalLengthTable) && BuildHuffmanTable(distanceLengths, distanceTable);
    }

    // 動的ハフマンブロックの符号表をFBX内の圧縮データから読み取る
    bool ReadDynamicHuffmanTables(DeflateBitReader& reader, DeflateHuffmanTable& literalLengthTable, DeflateHuffmanTable& distanceTable)
    {
        uint32_t hlit = 0;
        uint32_t hdist = 0;
        uint32_t hclen = 0;
        if (!reader.ReadBits(5, hlit) || !reader.ReadBits(5, hdist) || !reader.ReadBits(4, hclen))
        {
            return false;
        }

        const int literalLengthCount = static_cast<int>(hlit) + 257;
        const int distanceCount = static_cast<int>(hdist) + 1;
        const int codeLengthCount = static_cast<int>(hclen) + 4;
        const int codeLengthOrder[19] =
        {
            16, 17, 18, 0, 8, 7, 9, 6, 10, 5,
            11, 4, 12, 3, 13, 2, 14, 1, 15
        };

        std::vector<int> codeLengthLengths(19, 0);
        for (int i = 0; i < codeLengthCount; ++i)
        {
            uint32_t length = 0;
            if (!reader.ReadBits(3, length))
            {
                return false;
            }
            codeLengthLengths[codeLengthOrder[i]] = static_cast<int>(length);
        }

        DeflateHuffmanTable codeLengthTable;
        if (!BuildHuffmanTable(codeLengthLengths, codeLengthTable))
        {
            return false;
        }

        std::vector<int> combinedLengths;
        combinedLengths.reserve(static_cast<size_t>(literalLengthCount + distanceCount));
        while (combinedLengths.size() < static_cast<size_t>(literalLengthCount + distanceCount))
        {
            int symbol = 0;
            if (!DecodeHuffmanSymbol(reader, codeLengthTable, symbol))
            {
                return false;
            }

            if (symbol <= 15)
            {
                combinedLengths.push_back(symbol);
            }
            else if (symbol == 16)
            {
                if (combinedLengths.empty())
                {
                    return false;
                }
                uint32_t extra = 0;
                if (!reader.ReadBits(2, extra))
                {
                    return false;
                }
                const int repeatCount = static_cast<int>(extra) + 3;
                const int previous = combinedLengths.back();
                for (int i = 0; i < repeatCount; ++i)
                {
                    combinedLengths.push_back(previous);
                }
            }
            else if (symbol == 17)
            {
                uint32_t extra = 0;
                if (!reader.ReadBits(3, extra))
                {
                    return false;
                }
                const int repeatCount = static_cast<int>(extra) + 3;
                for (int i = 0; i < repeatCount; ++i)
                {
                    combinedLengths.push_back(0);
                }
            }
            else if (symbol == 18)
            {
                uint32_t extra = 0;
                if (!reader.ReadBits(7, extra))
                {
                    return false;
                }
                const int repeatCount = static_cast<int>(extra) + 11;
                for (int i = 0; i < repeatCount; ++i)
                {
                    combinedLengths.push_back(0);
                }
            }
        }

        combinedLengths.resize(static_cast<size_t>(literalLengthCount + distanceCount));
        const std::vector<int> literalLengths(combinedLengths.begin(), combinedLengths.begin() + literalLengthCount);
        const std::vector<int> distanceLengths(combinedLengths.begin() + literalLengthCount, combinedLengths.end());
        return BuildHuffmanTable(literalLengths, literalLengthTable) && BuildHuffmanTable(distanceLengths, distanceTable);
    }

    bool InflateHuffmanBlock(DeflateBitReader& reader, const DeflateHuffmanTable& literalLengthTable, const DeflateHuffmanTable& distanceTable, std::vector<unsigned char>& output)
    {
        static const int LENGTH_BASE[29] =
        {
            3, 4, 5, 6, 7, 8, 9, 10,
            11, 13, 15, 17, 19, 23, 27, 31,
            35, 43, 51, 59, 67, 83, 99, 115,
            131, 163, 195, 227, 258
        };
        static const int LENGTH_EXTRA[29] =
        {
            0, 0, 0, 0, 0, 0, 0, 0,
            1, 1, 1, 1, 2, 2, 2, 2,
            3, 3, 3, 3, 4, 4, 4, 4,
            5, 5, 5, 5, 0
        };
        static const int DISTANCE_BASE[30] =
        {
            1, 2, 3, 4, 5, 7, 9, 13,
            17, 25, 33, 49, 65, 97, 129, 193,
            257, 385, 513, 769, 1025, 1537, 2049, 3073,
            4097, 6145, 8193, 12289, 16385, 24577
        };
        static const int DISTANCE_EXTRA[30] =
        {
            0, 0, 0, 0, 1, 1, 2, 2,
            3, 3, 4, 4, 5, 5, 6, 6,
            7, 7, 8, 8, 9, 9, 10, 10,
            11, 11, 12, 12, 13, 13
        };

        for (;;)
        {
            int symbol = 0;
            if (!DecodeHuffmanSymbol(reader, literalLengthTable, symbol))
            {
                return false;
            }

            if (symbol < 256)
            {
                output.push_back(static_cast<unsigned char>(symbol));
                continue;
            }

            if (symbol == 256)
            {
                return true;
            }

            if (symbol < 257 || symbol > 285)
            {
                return false;
            }

            const int lengthIndex = symbol - 257;
            uint32_t lengthExtra = 0;
            if (LENGTH_EXTRA[lengthIndex] > 0 && !reader.ReadBits(LENGTH_EXTRA[lengthIndex], lengthExtra))
            {
                return false;
            }
            const int copyLength = LENGTH_BASE[lengthIndex] + static_cast<int>(lengthExtra);

            int distanceSymbol = 0;
            if (!DecodeHuffmanSymbol(reader, distanceTable, distanceSymbol) || distanceSymbol < 0 || distanceSymbol >= 30)
            {
                return false;
            }

            uint32_t distanceExtra = 0;
            if (DISTANCE_EXTRA[distanceSymbol] > 0 && !reader.ReadBits(DISTANCE_EXTRA[distanceSymbol], distanceExtra))
            {
                return false;
            }
            const int copyDistance = DISTANCE_BASE[distanceSymbol] + static_cast<int>(distanceExtra);
            if (copyDistance <= 0 || static_cast<size_t>(copyDistance) > output.size())
            {
                return false;
            }

            for (int i = 0; i < copyLength; ++i)
            {
                output.push_back(output[output.size() - static_cast<size_t>(copyDistance)]);
            }
        }
    }

    // FBXのencoding=1配列をzlib形式として展開する
    bool InflateZlibData(const unsigned char* compressedData, size_t compressedSize, size_t expectedSize, std::vector<unsigned char>& output)
    {
        output.clear();
        output.reserve(expectedSize);

        if (compressedSize < 6)
        {
            return false;
        }

        const unsigned char cmf = compressedData[0];
        const unsigned char flg = compressedData[1];
        if ((cmf & 0x0F) != 8 || (((static_cast<int>(cmf) << 8) + flg) % 31) != 0 || (flg & 0x20) != 0)
        {
            return false;
        }

        DeflateBitReader reader(compressedData + 2, compressedSize - 6);
        bool isFinalBlock = false;
        while (!isFinalBlock)
        {
            uint32_t finalBit = 0;
            uint32_t blockType = 0;
            if (!reader.ReadBits(1, finalBit) || !reader.ReadBits(2, blockType))
            {
                return false;
            }

            isFinalBlock = finalBit != 0;
            if (blockType == 0)
            {
                reader.AlignToByte();
                if (reader.GetByteOffset() + 4 > compressedSize - 6)
                {
                    return false;
                }

                const size_t byteOffset = reader.GetByteOffset();
                const unsigned char* blockData = compressedData + 2 + byteOffset;
                const uint16_t length = static_cast<uint16_t>(blockData[0] | (blockData[1] << 8));
                const uint16_t invertedLength = static_cast<uint16_t>(blockData[2] | (blockData[3] << 8));
                if (static_cast<uint16_t>(length ^ 0xFFFFu) != invertedLength)
                {
                    return false;
                }

                uint32_t dummy = 0;
                for (int i = 0; i < 32; ++i)
                {
                    if (!reader.ReadBits(1, dummy))
                    {
                        return false;
                    }
                }
                if (!reader.ReadBytes(length, output))
                {
                    return false;
                }
            }
            else if (blockType == 1 || blockType == 2)
            {
                DeflateHuffmanTable literalLengthTable;
                DeflateHuffmanTable distanceTable;
                const bool tableOk = (blockType == 1)
                    ? BuildFixedHuffmanTables(literalLengthTable, distanceTable)
                    : ReadDynamicHuffmanTables(reader, literalLengthTable, distanceTable);
                if (!tableOk || !InflateHuffmanBlock(reader, literalLengthTable, distanceTable, output))
                {
                    return false;
                }
            }
            else
            {
                return false;
            }

            if (output.size() > expectedSize)
            {
                return false;
            }
        }

        return output.size() == expectedSize;
    }

    // 圧縮されていないFBX配列を読む。今回の簡易ローダーは頂点/UVなどの基本配列だけを対象にする
    template <typename T>
    bool ReadFbxArrayProperty(const std::vector<unsigned char>& bytes, size_t& offset, std::vector<T>& output)
    {
        const FbxArrayHeader header = ReadFbxArrayHeader(bytes, offset);
        const size_t compressedRequiredBytes = static_cast<size_t>(header.count) * sizeof(T);
        if (header.encoding == 1)
        {
            if (offset + header.byteLength > bytes.size())
            {
                offset = bytes.size();
                return false;
            }

            // FBXのencoding=1はzlib圧縮配列。展開してから通常の配列としてコピーする
            std::vector<unsigned char> decompressedBytes;
            const bool inflated = InflateZlibData(bytes.data() + offset, header.byteLength, compressedRequiredBytes, decompressedBytes);
            offset += header.byteLength;
            if (!inflated)
            {
                return false;
            }

            output.resize(header.count);
            std::memcpy(output.data(), decompressedBytes.data(), compressedRequiredBytes);
            return true;
        }
        if (header.encoding != 0)
        {
            // FBX SDKなしの簡易ローダーではzlib圧縮配列は扱わない
            offset += header.byteLength;
            return false;
        }

        const size_t requiredBytes = static_cast<size_t>(header.count) * sizeof(T);
        if (offset + requiredBytes > bytes.size())
        {
            offset = bytes.size();
            return false;
        }

        output.resize(header.count);
        std::memcpy(output.data(), bytes.data() + offset, requiredBytes);
        offset += requiredBytes;
        return true;
    }

    // 1つのFBXノードヘッダーを読み、プロパティと子ノードの範囲を計算する
    // FBX 7500以降はendOffset/propertyCount/propertyListLengthが64bitになるため、
    bool ReadFbxNodeHeader(const std::vector<unsigned char>& bytes, size_t& offset, FbxNode& node, bool use64BitNodeHeader)
    {
        const size_t headerSize = use64BitNodeHeader ? 25 : 13;
        if (offset + headerSize > bytes.size())
        {
            return false;
        }

        uint64_t endOffset = 0;
        uint64_t propertyCount = 0;
        uint64_t propertyListLength = 0;
        if (use64BitNodeHeader)
        {
            endOffset = ReadBinaryValue<uint64_t>(bytes, offset);
            propertyCount = ReadBinaryValue<uint64_t>(bytes, offset);
            propertyListLength = ReadBinaryValue<uint64_t>(bytes, offset);
        }
        else
        {
            endOffset = ReadBinaryValue<uint32_t>(bytes, offset);
            propertyCount = ReadBinaryValue<uint32_t>(bytes, offset);
            propertyListLength = ReadBinaryValue<uint32_t>(bytes, offset);
        }
        const unsigned char nameLength = ReadBinaryValue<unsigned char>(bytes, offset);

        if (endOffset == 0 && propertyCount == 0 && propertyListLength == 0 && nameLength == 0)
        {
            node = {};
            return false;
        }

        if (offset + nameLength > bytes.size())
        {
            return false;
        }

        node.name.assign(reinterpret_cast<const char*>(bytes.data() + offset), nameLength);
        offset += nameLength;
        node.propertyStart = offset;
        node.propertyEnd = offset + static_cast<size_t>(propertyListLength);
        node.childrenStart = node.propertyEnd;
        node.endOffset = static_cast<size_t>(endOffset);
        return node.propertyEnd <= bytes.size() && node.endOffset <= bytes.size() && node.propertyEnd <= node.endOffset;
    }

    bool SkipFbxProperty(const std::vector<unsigned char>& bytes, size_t& offset)
    {
        if (offset >= bytes.size())
        {
            return false;
        }

        const char type = static_cast<char>(bytes[offset++]);
        switch (type)
        {
        case 'Y': offset += 2; return offset <= bytes.size();
        case 'C': offset += 1; return offset <= bytes.size();
        case 'I': offset += 4; return offset <= bytes.size();
        case 'F': offset += 4; return offset <= bytes.size();
        case 'D': offset += 8; return offset <= bytes.size();
        case 'L': offset += 8; return offset <= bytes.size();
        case 'S':
        case 'R':
        {
            const uint32_t length = ReadBinaryValue<uint32_t>(bytes, offset);
            offset += length;
            return offset <= bytes.size();
        }
        case 'f':
        case 'd':
        case 'l':
        case 'i':
        case 'b':
        {
            const FbxArrayHeader header = ReadFbxArrayHeader(bytes, offset);
            offset += header.byteLength;
            return offset <= bytes.size();
        }
        default:
            return false;
        }
    }

    std::string ReadFirstStringProperty(const std::vector<unsigned char>& bytes, const FbxNode& node)
    {
        size_t offset = node.propertyStart;
        if (offset >= node.propertyEnd || static_cast<char>(bytes[offset++]) != 'S')
        {
            return {};
        }
        return ReadFbxStringProperty(bytes, offset);
    }

    // FBXのPノードなどが持つプロパティを読み、最初の文字列名と数値プロパティを取り出す
    bool ReadFbxPropertyNameAndNumbers(const std::vector<unsigned char>& bytes, const FbxNode& node, std::string& propertyName, std::vector<double>& numbers)
    {
        propertyName.clear();
        numbers.clear();

        size_t offset = node.propertyStart;
        while (offset < node.propertyEnd && offset < bytes.size())
        {
            const char type = static_cast<char>(bytes[offset++]);
            switch (type)
            {
            case 'Y':
                numbers.push_back(static_cast<double>(ReadBinaryValue<int16_t>(bytes, offset)));
                break;
            case 'C':
                numbers.push_back(ReadBinaryValue<unsigned char>(bytes, offset) != 0 ? 1.0 : 0.0);
                break;
            case 'I':
                numbers.push_back(static_cast<double>(ReadBinaryValue<int32_t>(bytes, offset)));
                break;
            case 'F':
                numbers.push_back(static_cast<double>(ReadBinaryValue<float>(bytes, offset)));
                break;
            case 'D':
                numbers.push_back(ReadBinaryValue<double>(bytes, offset));
                break;
            case 'L':
                numbers.push_back(static_cast<double>(ReadBinaryValue<int64_t>(bytes, offset)));
                break;
            case 'S':
            {
                const std::string value = ReadFbxStringProperty(bytes, offset);
                if (propertyName.empty())
                {
                    propertyName = value;
                }
                break;
            }
            case 'R':
            {
                const uint32_t length = ReadBinaryValue<uint32_t>(bytes, offset);
                offset += length;
                break;
            }
            case 'f':
            case 'd':
            case 'l':
            case 'i':
            case 'b':
            {
                const FbxArrayHeader header = ReadFbxArrayHeader(bytes, offset);
                offset += header.byteLength;
                break;
            }
            default:
                return false;
            }
        }

        return !propertyName.empty();
    }

    // FBXノードが持つ配列プロパティをdoubleとして読む
    bool ReadDoubleArrayNode(const std::vector<unsigned char>& bytes, const FbxNode& node, std::vector<double>& output)
    {
        size_t offset = node.propertyStart;
        if (offset >= node.propertyEnd || static_cast<char>(bytes[offset++]) != 'd')
        {
            return false;
        }
        return ReadFbxArrayProperty(bytes, offset, output);
    }

    // FBXノードが持つ配列プロパティをintとして読む
    bool ReadIntArrayNode(const std::vector<unsigned char>& bytes, const FbxNode& node, std::vector<int>& output)
    {
        size_t offset = node.propertyStart;
        if (offset >= node.propertyEnd || static_cast<char>(bytes[offset++]) != 'i')
        {
            return false;
        }
        return ReadFbxArrayProperty(bytes, offset, output);
    }

    // use64BitNodeHeaderはFBX 7500以降の新しいノードヘッダーを読むために使う
    void ReadFbxMeshNodes(const std::vector<unsigned char>& bytes, size_t start, size_t end, FbxMeshData& mesh, bool& unsupportedCompression, bool use64BitNodeHeader)
    {
        size_t offset = start;
        const size_t headerSize = use64BitNodeHeader ? 25 : 13;
        while (offset + headerSize <= end)
        {
            const size_t nodeStart = offset;
            FbxNode node = {};
            if (!ReadFbxNodeHeader(bytes, offset, node, use64BitNodeHeader))
            {
                return;
            }

            if (node.endOffset <= nodeStart)
            {
                return;
            }

            if (node.name == "Vertices")
            {
                std::vector<double> values;
                if (ReadDoubleArrayNode(bytes, node, values))
                {
                    // FBX内に球本体と縫い目のような複数Geometryがある場合、前のGeometryを消さずに後ろへ追加する
                    mesh.currentPositionBase = mesh.positions.size();
                    const size_t vertexCount = values.size() / 3;

                    // マテリアル接続を完全解析しない簡易FBXローダーなので、頂点数で見分けて本体は白、縫い目は赤にする
                    const bool looksLikeBallBodyGeometry = vertexCount > 0 && vertexCount < 10000;
                    const Vector3 geometryColor = looksLikeBallBodyGeometry
                        ? Vector3{ 1.0f, 1.0f, 1.0f }
                        : Vector3{ 0.92f, 0.02f, 0.02f };

                    for (size_t i = 0; i + 2 < values.size(); i += 3)
                    {
                        mesh.positions.push_back({ static_cast<float>(values[i]), static_cast<float>(values[i + 1]), static_cast<float>(values[i + 2]) });
                        mesh.positionColors.push_back(geometryColor);
                    }
                }
                else
                {
                    unsupportedCompression = true;
                }
            }
            else if (node.name == "PolygonVertexIndex")
            {
                std::vector<int> values;
                if (ReadIntArrayNode(bytes, node, values))
                {
                    for (int rawIndex : values)
                    {
                        if (rawIndex < 0)
                        {
                            const int positionIndex = -rawIndex - 1;
                            const int adjustedIndex = positionIndex + static_cast<int>(mesh.currentPositionBase);
                            mesh.polygonIndices.push_back(-(adjustedIndex + 1));
                        }
                        else
                        {
                            mesh.polygonIndices.push_back(rawIndex + static_cast<int>(mesh.currentPositionBase));
                        }
                    }
                }
                else
                {
                    unsupportedCompression = true;
                }
            }
            else if (node.name == "Normals")
            {
                std::vector<double> values;
                if (ReadDoubleArrayNode(bytes, node, values))
                {
                    for (size_t i = 0; i + 2 < values.size(); i += 3)
                    {
                        mesh.normals.push_back(NormalizeOrFallback({ static_cast<float>(values[i]), static_cast<float>(values[i + 1]), static_cast<float>(values[i + 2]) }, { 0.0f, 1.0f, 0.0f }));
                    }
                }
                else
                {
                    unsupportedCompression = true;
                }
            }
            else if (node.name == "UV")
            {
                std::vector<double> values;
                if (ReadDoubleArrayNode(bytes, node, values))
                {
                    // UVもGeometryごとに0始まりで入るため、前のUVを残して後ろへ追加する
                    mesh.currentUvBase = mesh.uvs.size();
                    for (size_t i = 0; i + 1 < values.size(); i += 2)
                    {
                        mesh.uvs.push_back({ static_cast<float>(values[i]), 1.0f - static_cast<float>(values[i + 1]) });
                    }
                }
                else
                {
                    unsupportedCompression = true;
                }
            }
            else if (node.name == "UVIndex")
            {
                std::vector<int> values;
                if (ReadIntArrayNode(bytes, node, values))
                {
                    for (int uvIndex : values)
                    {
                        mesh.uvIndices.push_back(uvIndex + static_cast<int>(mesh.currentUvBase));
                    }
                }
                else
                {
                    unsupportedCompression = true;
                }
            }
            else if (node.name == "MappingInformationType")
            {
                const std::string value = ReadFirstStringProperty(bytes, node);
                if (mesh.uvMapping.empty())
                {
                    mesh.uvMapping = value;
                }
                if (mesh.normalMapping.empty())
                {
                    mesh.normalMapping = value;
                }
            }
            else if (node.name == "ReferenceInformationType")
            {
                const std::string value = ReadFirstStringProperty(bytes, node);
                if (mesh.uvReference.empty())
                {
                    mesh.uvReference = value;
                }
                if (mesh.normalReference.empty())
                {
                    mesh.normalReference = value;
                }
            }
            else if (node.name == "P")
            {
                std::string propertyName;
                std::vector<double> numbers;
                if (ReadFbxPropertyNameAndNumbers(bytes, node, propertyName, numbers) &&
                    (propertyName == "DiffuseColor" || propertyName == "Diffuse") &&
                    numbers.size() >= 3)
                {
                    // MayaのFBXに入っているマテリアルの拡散色
                    // テクスチャ画像が無いモデルでも、このRGBを頂点色として使えばC++画面に色を出せる
                    mesh.materialColor = {
                        static_cast<float>((std::max)(0.0, (std::min)(1.0, numbers[0]))),
                        static_cast<float>((std::max)(0.0, (std::min)(1.0, numbers[1]))),
                        static_cast<float>((std::max)(0.0, (std::min)(1.0, numbers[2]))),
                    };
                    mesh.hasMaterialColor = true;
                }
            }

            if (node.childrenStart < node.endOffset)
            {
                ReadFbxMeshNodes(bytes, node.childrenStart, node.endOffset, mesh, unsupportedCompression, use64BitNodeHeader);
            }

            offset = node.endOffset;
        }
    }
}

bool ObjModel::LoadFromObj(const std::string& filePath, float modelScale)
{
    // 読み直しに対応できるよう、先に古いモデル情報とテクスチャ情報を消す
    m_vertices.clear();
    m_baseColorTexture = {};
    m_normalTexture = {};
    m_specularTexture = {};
    m_ambientOcclusionTexture = {};
    m_sourcePath = filePath;
    m_localDiameter = 0.0f;
    m_localSize = {};
    m_localLongestAxisDirection = { 1.0f, 0.0f, 0.0f };
    m_loaded = false;

    std::ifstream file(filePath);
    if (!file)
    {
        file.open("EmploymentWork\\" + filePath);
    }
    if (!file)
    {
        file.open("..\\..\\EmploymentWork\\" + filePath);
    }
    if (!file)
    {
        return false;
    }

    // OBJのv/vt/vn行から読み取った元データ。face行で番号参照される
    std::vector<Vector3> sourcePositions;
    std::vector<Vec2> sourceTexcoords;
    std::vector<Vector3> sourceNormals;

    Vector3 minPosition = { 0.0f, 0.0f, 0.0f };
    Vector3 maxPosition = { 0.0f, 0.0f, 0.0f };
    bool hasPosition = false;

    // OBJを1行ずつ読み、頂点位置・UV・法線・面情報を取り出す
    std::string line;
    while (std::getline(file, line))
    {
        std::istringstream stream(line);
        std::string tag;
        stream >> tag;

        if (tag == "v")
        {
            Vector3 position = {};
            stream >> position.x >> position.y >> position.z;
            sourcePositions.push_back(position);

            if (!hasPosition)
            {
                minPosition = position;
                maxPosition = position;
                hasPosition = true;
            }
            else
            {
                minPosition.x = std::min(minPosition.x, position.x);
                minPosition.y = std::min(minPosition.y, position.y);
                minPosition.z = std::min(minPosition.z, position.z);
                maxPosition.x = std::max(maxPosition.x, position.x);
                maxPosition.y = std::max(maxPosition.y, position.y);
                maxPosition.z = std::max(maxPosition.z, position.z);
            }
        }
        else if (tag == "vt")
        {
            Vec2 texcoord = {};
            stream >> texcoord.u >> texcoord.v;

            // OBJのV方向は画像形式と上下が逆に見えることが多いため、DirectXで自然に見えるよう反転する
            texcoord.v = 1.0f - texcoord.v;
            sourceTexcoords.push_back(texcoord);
        }
        else if (tag == "vn")
        {
            Vector3 normal = {};
            stream >> normal.x >> normal.y >> normal.z;
            sourceNormals.push_back(NormalizeOrFallback(normal, { 0.0f, 1.0f, 0.0f }));
        }
    }

    if (sourcePositions.empty())
    {
        return false;
    }

    const Vector3 center = (minPosition + maxPosition) * 0.5f;

    // 読み込み倍率を掛けた後のモデル直径。描画側で実寸へ合わせる時の基準になる
    const float sizeX = (maxPosition.x - minPosition.x) * std::fabs(modelScale);
    const float sizeY = (maxPosition.y - minPosition.y) * std::fabs(modelScale);
    const float sizeZ = (maxPosition.z - minPosition.z) * std::fabs(modelScale);
    m_localDiameter = (std::max)(sizeX, (std::max)(sizeY, sizeZ));
    m_localSize = { sizeX, sizeY, sizeZ };
    m_localLongestAxisDirection = SelectLongestLocalAxisDirection(m_localSize);

    file.clear();
    file.seekg(0, std::ios::beg);

    // Baseball_02のOBJは外部mtlが同梱されていないため、OBJ内の材質名から白球と赤い縫い目を復元する
    // それ以外のOBJは従来の予備色を使い、このモデル専用の色分けが他のモデルへ影響しないようにする
    const bool isBaseballModel =
        filePath.find("Baseball_02") != std::string::npos ||
        filePath.find("Baseball_ball.obj") != std::string::npos;
    Vector3 currentFallbackColor = { 0.62f, 0.56f, 0.48f };

    while (std::getline(file, line))
    {
        std::istringstream stream(line);
        std::string tag;
        stream >> tag;

        if (tag == "usemtl" && isBaseballModel)
        {
            std::string materialName;
            stream >> materialName;

            currentFallbackColor = (materialName == "Material.001")
                ? Vector3{ 0.72f, 0.035f, 0.025f }
                : Vector3{ 0.96f, 0.97f, 0.94f };
            continue;
        }

        if (tag != "f")
        {
            continue;
        }

        std::vector<FaceVertexIndex> faceIndices;
        std::string token;
        while (stream >> token)
        {
            FaceVertexIndex index = {};
            if (ParseFaceVertexIndex(token, index))
            {
                faceIndices.push_back(index);
            }
        }

        if (faceIndices.size() < 3)
        {
            continue;
        }

        // OBJの番号からRenderer用頂点を作る小さな関数
        const auto makeVertex = [&](const FaceVertexIndex& index) -> Renderer::MeshVertex
        {
            Renderer::MeshVertex vertex = {};

            const int positionIndex = ToZeroBasedIndex(index.positionIndex, sourcePositions.size());
            if (positionIndex >= 0)
            {
                vertex.position = (sourcePositions[static_cast<size_t>(positionIndex)] - center) * modelScale;
            }

            const int texcoordIndex = ToZeroBasedIndex(index.texcoordIndex, sourceTexcoords.size());
            if (texcoordIndex >= 0)
            {
                const Vec2& texcoord = sourceTexcoords[static_cast<size_t>(texcoordIndex)];
                vertex.u = texcoord.u;
                vertex.v = texcoord.v;
            }

            const int normalIndex = ToZeroBasedIndex(index.normalIndex, sourceNormals.size());
            if (normalIndex >= 0)
            {
                vertex.normal = sourceNormals[static_cast<size_t>(normalIndex)];
            }

            // テクスチャがない場合の予備色。野球ボールでは直前のusemtlから白球/赤縫い目を入れ
            vertex.r = currentFallbackColor.x;
            vertex.g = currentFallbackColor.y;
            vertex.b = currentFallbackColor.z;
            vertex.a = 1.0f;
            return vertex;
        };

        // 三角形ごとに接線を計算して、法線マップの凹凸方向が正しく出るようにする
        const auto pushTriangle = [&](Renderer::MeshVertex v0, Renderer::MeshVertex v1, Renderer::MeshVertex v2)
        {
            const Vector3 edge1 = v1.position - v0.position;
            const Vector3 edge2 = v2.position - v0.position;
            const float du1 = v1.u - v0.u;
            const float dv1 = v1.v - v0.v;
            const float du2 = v2.u - v0.u;
            const float dv2 = v2.v - v0.v;
            const float denominator = du1 * dv2 - du2 * dv1;

            Vector3 tangent = { 1.0f, 0.0f, 0.0f };
            if (std::fabs(denominator) > 0.00001f)
            {
                const float inverse = 1.0f / denominator;
                tangent = (edge1 * dv2 - edge2 * dv1) * inverse;
            }

            // OBJに法線がない場合でも最低限ライトが当たるよう、面法線を補う
            const Vector3 faceNormal = NormalizeOrFallback(Cross(edge1, edge2), { 0.0f, 1.0f, 0.0f });
            v0.normal = NormalizeOrFallback(v0.normal, faceNormal);
            v1.normal = NormalizeOrFallback(v1.normal, faceNormal);
            v2.normal = NormalizeOrFallback(v2.normal, faceNormal);
            v0.tangent = NormalizeOrFallback(tangent, { 1.0f, 0.0f, 0.0f });
            v1.tangent = v0.tangent;
            v2.tangent = v0.tangent;

            m_vertices.push_back(v0);
            m_vertices.push_back(v1);
            m_vertices.push_back(v2);
        };

        for (size_t i = 1; i + 1 < faceIndices.size(); ++i)
        {
            pushTriangle(makeVertex(faceIndices[0]), makeVertex(faceIndices[i]), makeVertex(faceIndices[i + 1]));
        }
    }

    m_loaded = !m_vertices.empty();
    if (m_loaded)
    {
        LoadModelTextures(filePath);
    }
    return m_loaded;
}

bool ObjModel::LoadTexturedSphere(const std::string& sourcePath, const std::string& baseColorPath, const std::string& normalPath, const std::string& roughnessPath, float radius, int sliceCount, int stackCount)
{
    m_vertices.clear();
    m_baseColorTexture = {};
    m_normalTexture = {};
    m_specularTexture = {};
    m_ambientOcclusionTexture = {};
    m_sourcePath = sourcePath;
    m_localDiameter = 0.0f;
    m_localSize = {};
    m_localLongestAxisDirection = { 1.0f, 0.0f, 0.0f };
    m_loaded = false;

    sliceCount = (std::max)(sliceCount, 8);
    stackCount = (std::max)(stackCount, 4);
    radius = (std::max)(radius, 0.01f);
    m_localDiameter = radius * 2.0f;
    m_localSize = { m_localDiameter, m_localDiameter, m_localDiameter };
    m_localLongestAxisDirection = { 1.0f, 0.0f, 0.0f };

    const auto makeVertex = [&](float u, float v) -> Renderer::MeshVertex
    {
        const float theta = u * 2.0f * 3.1415926535f;
        const float phi = v * 3.1415926535f;
        const float sinPhi = std::sin(phi);
        const float cosPhi = std::cos(phi);
        const float sinTheta = std::sin(theta);
        const float cosTheta = std::cos(theta);

        Renderer::MeshVertex vertex = {};
        vertex.position = { radius * sinPhi * cosTheta, radius * cosPhi, radius * sinPhi * sinTheta };
        vertex.normal = NormalizeOrFallback(vertex.position, { 0.0f, 1.0f, 0.0f });

        // 球の横方向へ伸びる接線。法線マップの向きを計算するために使う
        vertex.tangent = NormalizeOrFallback({ -sinTheta, 0.0f, cosTheta }, { 1.0f, 0.0f, 0.0f });
        vertex.u = u;
        vertex.v = v;
        vertex.r = 1.0f;
        vertex.g = 1.0f;
        vertex.b = 1.0f;
        vertex.a = 1.0f;
        return vertex;
    };

    for (int stack = 0; stack < stackCount; ++stack)
    {
        const float v0 = static_cast<float>(stack) / static_cast<float>(stackCount);
        const float v1 = static_cast<float>(stack + 1) / static_cast<float>(stackCount);

        for (int slice = 0; slice < sliceCount; ++slice)
        {
            const float u0 = static_cast<float>(slice) / static_cast<float>(sliceCount);
            const float u1 = static_cast<float>(slice + 1) / static_cast<float>(sliceCount);

            const Renderer::MeshVertex topLeft = makeVertex(u0, v0);
            const Renderer::MeshVertex topRight = makeVertex(u1, v0);
            const Renderer::MeshVertex bottomLeft = makeVertex(u0, v1);
            const Renderer::MeshVertex bottomRight = makeVertex(u1, v1);

            m_vertices.push_back(topLeft);
            m_vertices.push_back(bottomLeft);
            m_vertices.push_back(topRight);

            m_vertices.push_back(topRight);
            m_vertices.push_back(bottomLeft);
            m_vertices.push_back(bottomRight);
        }
    }

    // Baseball用テクスチャを明示パスで読み込む。Roughness画像は既存シェーダーの反射強度入力として渡す
    m_baseColorTexture = Renderer::LoadTextureFromFile(baseColorPath);
    m_normalTexture = Renderer::LoadTextureFromFile(normalPath);
    m_specularTexture = Renderer::LoadTextureFromFile(roughnessPath);
    m_ambientOcclusionTexture = {};

    m_loaded = !m_vertices.empty();
    return m_loaded;
}

bool ObjModel::LoadFromFbx(const std::string& filePath, const std::string& baseColorPath, const std::string& normalPath, const std::string& roughnessPath, float modelScale)
{
    // 既存モデル情報を消してから、FBXのメッシュへ差し替える
    m_vertices.clear();
    m_baseColorTexture = {};
    m_normalTexture = {};
    m_specularTexture = {};
    m_ambientOcclusionTexture = {};
    m_sourcePath = filePath;
    m_localDiameter = 0.0f;
    m_localSize = {};
    m_localLongestAxisDirection = { 1.0f, 0.0f, 0.0f };
    m_loaded = false;

    // 実行ディレクトリの違いに対応するため、OBJと同じように複数の相対パスを試す
    std::ifstream file(filePath, std::ios::binary);
    if (!file)
    {
        file.open("EmploymentWork\\" + filePath, std::ios::binary);
    }
    if (!file)
    {
        file.open("..\\..\\EmploymentWork\\" + filePath, std::ios::binary);
    }
    if (!file)
    {
        return false;
    }

    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.size() < 27)
    {
        return false;
    }

    // Binary FBXの識別子。テキストFBXはこの簡易ローダーでは扱わない
    const char binaryHeader[] = "Kaydara FBX Binary  ";
    if (std::memcmp(bytes.data(), binaryHeader, sizeof(binaryHeader) - 1) != 0)
    {
        return false;
    }

    // Binary FBXヘッダー直後のバージョン
    // 7500以降はノードヘッダーが64bit形式になるため、Baseball_Bat.fbxなど新しいFBX用に切り替える
    size_t versionOffset = 23;
    const uint32_t fbxVersion = ReadBinaryValue<uint32_t>(bytes, versionOffset);
    const bool use64BitNodeHeader = fbxVersion >= 7500;

    FbxMeshData mesh = {};
    bool unsupportedCompression = false;
    ReadFbxMeshNodes(bytes, 27, bytes.size(), mesh, unsupportedCompression, use64BitNodeHeader);
    if (unsupportedCompression || mesh.positions.empty() || mesh.polygonIndices.empty())
    {
        return false;
    }

    // FBX座標をゲーム内で扱いやすいよう、中心寄せしてスケールする
    Vector3 minPosition = mesh.positions.front();
    Vector3 maxPosition = mesh.positions.front();
    for (const Vector3& position : mesh.positions)
    {
        minPosition.x = (std::min)(minPosition.x, position.x);
        minPosition.y = (std::min)(minPosition.y, position.y);
        minPosition.z = (std::min)(minPosition.z, position.z);
        maxPosition.x = (std::max)(maxPosition.x, position.x);
        maxPosition.y = (std::max)(maxPosition.y, position.y);
        maxPosition.z = (std::max)(maxPosition.z, position.z);
    }
    const Vector3 center = (minPosition + maxPosition) * 0.5f;

    // FBXの元サイズに読み込み倍率を掛けた後の最大直径
    const float sizeX = (maxPosition.x - minPosition.x) * std::fabs(modelScale);
    const float sizeY = (maxPosition.y - minPosition.y) * std::fabs(modelScale);
    const float sizeZ = (maxPosition.z - minPosition.z) * std::fabs(modelScale);
    m_localDiameter = (std::max)(sizeX, (std::max)(sizeY, sizeZ));
    m_localSize = { sizeX, sizeY, sizeZ };
    m_localLongestAxisDirection = SelectLongestLocalAxisDirection(m_localSize);

    std::vector<Renderer::MeshVertex> polygonVertices;
    // FBXが高ポリゴンすぎる場合は、ゲーム中の小さなボール表示に必要な数まで三角形を間引く
    // UVと法線はFBXの値をそのまま使うため、縫い目テクスチャの位置は元モデルに合わせたまま軽量化できる
    constexpr size_t MAX_FBX_RENDER_TRIANGLES = 120000;
    size_t totalSourceTriangles = 0;
    size_t polygonVertexCount = 0;
    for (int rawIndex : mesh.polygonIndices)
    {
        ++polygonVertexCount;
        if (rawIndex < 0)
        {
            if (polygonVertexCount >= 3)
            {
                totalSourceTriangles += polygonVertexCount - 2;
            }
            polygonVertexCount = 0;
        }
    }
    const size_t triangleStride = (std::max)(static_cast<size_t>(1), (totalSourceTriangles + MAX_FBX_RENDER_TRIANGLES - 1) / MAX_FBX_RENDER_TRIANGLES);
    const size_t reservedTriangleCount = (std::min)(totalSourceTriangles, MAX_FBX_RENDER_TRIANGLES);
    m_vertices.reserve(reservedTriangleCount * 3);

    size_t polygonVertexCounter = 0;
    size_t sourceTriangleCounter = 0;

    const auto makeVertex = [&](int positionIndex, size_t polygonVertexIndex) -> Renderer::MeshVertex
    {
        Renderer::MeshVertex vertex = {};
        if (positionIndex >= 0 && positionIndex < static_cast<int>(mesh.positions.size()))
        {
            vertex.position = (mesh.positions[static_cast<size_t>(positionIndex)] - center) * modelScale;
        }

        // UVはFBX内のUVIndexを優先する。これにより、Baseballの縫い目が元モデルのUV通りに貼られ
        int uvIndex = -1;
        if (!mesh.uvIndices.empty() && polygonVertexIndex < mesh.uvIndices.size())
        {
            uvIndex = mesh.uvIndices[polygonVertexIndex];
        }
        else
        {
            uvIndex = static_cast<int>(polygonVertexIndex);
        }
        if (uvIndex >= 0 && uvIndex < static_cast<int>(mesh.uvs.size()))
        {
            vertex.u = mesh.uvs[static_cast<size_t>(uvIndex)].u;
            vertex.v = mesh.uvs[static_cast<size_t>(uvIndex)].v;
        }

        // 法線はポリゴン頂点ごとの配列を優先し、なければ頂点番号で参照する
        if (polygonVertexIndex < mesh.normals.size())
        {
            vertex.normal = mesh.normals[polygonVertexIndex];
        }
        else if (positionIndex >= 0 && positionIndex < static_cast<int>(mesh.normals.size()))
        {
            vertex.normal = mesh.normals[static_cast<size_t>(positionIndex)];
        }

        // FBX内のGeometryごとに決めた色を頂点へ入れ
        Vector3 vertexColor = mesh.materialColor;
        if (positionIndex >= 0 && positionIndex < static_cast<int>(mesh.positionColors.size()))
        {
            vertexColor = mesh.positionColors[static_cast<size_t>(positionIndex)];
        }
        vertex.r = vertexColor.x;
        vertex.g = vertexColor.y;
        vertex.b = vertexColor.z;
        vertex.a = 1.0f;
        return vertex;
    };

    const auto pushTriangle = [&](Renderer::MeshVertex v0, Renderer::MeshVertex v1, Renderer::MeshVertex v2)
    {
        const Vector3 edge1 = v1.position - v0.position;
        const Vector3 edge2 = v2.position - v0.position;
        const float du1 = v1.u - v0.u;
        const float dv1 = v1.v - v0.v;
        const float du2 = v2.u - v0.u;
        const float dv2 = v2.v - v0.v;
        const float denominator = du1 * dv2 - du2 * dv1;

        Vector3 tangent = { 1.0f, 0.0f, 0.0f };
        if (std::fabs(denominator) > 0.00001f)
        {
            const float inverse = 1.0f / denominator;
            tangent = (edge1 * dv2 - edge2 * dv1) * inverse;
        }

        const Vector3 faceNormal = NormalizeOrFallback(Cross(edge1, edge2), { 0.0f, 1.0f, 0.0f });
        v0.normal = NormalizeOrFallback(v0.normal, faceNormal);
        v1.normal = NormalizeOrFallback(v1.normal, faceNormal);
        v2.normal = NormalizeOrFallback(v2.normal, faceNormal);
        v0.tangent = NormalizeOrFallback(tangent, { 1.0f, 0.0f, 0.0f });
        v1.tangent = v0.tangent;
        v2.tangent = v0.tangent;

        m_vertices.push_back(v0);
        m_vertices.push_back(v1);
        m_vertices.push_back(v2);
    };

    for (int rawIndex : mesh.polygonIndices)
    {
        const bool isPolygonEnd = rawIndex < 0;
        const int positionIndex = isPolygonEnd ? (-rawIndex - 1) : rawIndex;
        polygonVertices.push_back(makeVertex(positionIndex, polygonVertexCounter));
        ++polygonVertexCounter;

        if (isPolygonEnd)
        {
            for (size_t i = 1; i + 1 < polygonVertices.size(); ++i)
            {
                if ((sourceTriangleCounter % triangleStride) == 0)
                {
                    pushTriangle(polygonVertices[0], polygonVertices[i], polygonVertices[i + 1]);
                }
                ++sourceTriangleCounter;
            }
            polygonVertices.clear();
        }
    }

    if (m_vertices.empty())
    {
        return false;
    }

    // FBXの形状とUVに、Assets内のBaseballテクスチャを貼る
    m_baseColorTexture = Renderer::LoadTextureFromFile(baseColorPath);
    m_normalTexture = Renderer::LoadTextureFromFile(normalPath);
    m_specularTexture = Renderer::LoadTextureFromFile(roughnessPath);
    m_ambientOcclusionTexture = {};

    m_loaded = true;
    return true;
}

void ObjModel::Draw(const Vector3& position, const Vector3& rotationRadians, const Vector3& scale) const
{
    if (!m_loaded)
    {
        return;
    }

    if (m_baseColorTexture.shaderResourceView != nullptr)
    {
        Renderer::DrawTexturedTriangleMesh(m_vertices, position, rotationRadians, scale,
            &m_baseColorTexture, &m_normalTexture, &m_specularTexture, &m_ambientOcclusionTexture);
    }
    else
    {
        Renderer::DrawTriangleMesh(m_vertices, position, rotationRadians, scale);
    }
}

void ObjModel::DrawWithWorldMatrix(const DirectX::XMMATRIX& worldMatrix) const
{
    if (!m_loaded)
    {
        return;
    }

    // BaseColorが読めていれば質感付き描画、無ければFBXの材質色/頂点色を使う単色メッシュ描画に戻す
    // Baseball_02のようにテクスチャ無しで白い球・赤い縫い目を持つモデルは、後者で色分けを保つ
    if (m_baseColorTexture.shaderResourceView != nullptr)
    {
        Renderer::DrawTexturedTriangleMeshWithWorldMatrix(m_vertices, worldMatrix,
            &m_baseColorTexture, &m_normalTexture, &m_specularTexture, &m_ambientOcclusionTexture);
    }
    else
    {
        Renderer::DrawTriangleMeshWithWorldMatrix(m_vertices, worldMatrix);
    }
}

bool ObjModel::IsLoaded() const
{
    return m_loaded;
}

const std::string& ObjModel::GetSourcePath() const
{
    return m_sourcePath;
}

float ObjModel::GetLocalDiameter() const
{
    // LoadFromObj/LoadFromFbx/LoadTexturedSphereで計算した、読み込み後の最大直径
    return m_localDiameter;
}

Vector3 ObjModel::GetLocalSize() const
{
    // LoadFromObj/LoadFromFbx/LoadTexturedSphereで計算した、読み込み後のX/Y/Z方向サイズ
    return m_localSize;
}

Vector3 ObjModel::GetLocalLongestAxisDirection() const
{
    // バット角度を「FBXモデルのローカル長手方向」を基準に決めるために使う
    return m_localLongestAxisDirection;
}

bool ObjModel::ParseFaceVertexIndex(const std::string& token, FaceVertexIndex& vertexIndex)
{
    std::array<std::string, 3> parts = {};
    size_t start = 0;
    for (size_t partIndex = 0; partIndex < parts.size(); ++partIndex)
    {
        const size_t slash = token.find('/', start);
        parts[partIndex] = token.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (slash == std::string::npos)
        {
            break;
        }
        start = slash + 1;
    }

    try
    {
        if (!parts[0].empty()) { vertexIndex.positionIndex = std::stoi(parts[0]); }
        if (!parts[1].empty()) { vertexIndex.texcoordIndex = std::stoi(parts[1]); }
        if (!parts[2].empty()) { vertexIndex.normalIndex = std::stoi(parts[2]); }
    }
    catch (...)
    {
        return false;
    }

    return vertexIndex.positionIndex > 0;
}

void ObjModel::LoadModelTextures(const std::string& filePath)
{
    // "Assets\3DModel\Rock\Rock_2.obj" からフォルダと拡張子なしファイル名を取り出す
    const size_t separator = FindLastSeparator(filePath);
    const std::string directory = (separator == std::string::npos) ? std::string() : filePath.substr(0, separator + 1);
    const std::string fileName = (separator == std::string::npos) ? filePath : filePath.substr(separator + 1);
    const size_t dot = fileName.find_last_of('.');
    const std::string stem = (dot == std::string::npos) ? fileName : fileName.substr(0, dot);

    // Rock_2.objなら Rock_2_Tex フォルダを探する。別モデルでも同じ命名なら差し替えやすい形
    const std::string textureDirectory = directory + stem + "_Tex\\";
    m_baseColorTexture = Renderer::LoadTextureFromFile(textureDirectory + stem + "_Base_Color.jpg");
    m_normalTexture = Renderer::LoadTextureFromFile(textureDirectory + stem + "_Normal.jpg");
    m_specularTexture = Renderer::LoadTextureFromFile(textureDirectory + stem + "_Specular.jpg");
    m_ambientOcclusionTexture = Renderer::LoadTextureFromFile(textureDirectory + stem + "_Mixed_AO.jpg");
}
