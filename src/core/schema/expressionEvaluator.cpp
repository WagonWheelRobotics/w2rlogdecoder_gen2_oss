#include "expressionEvaluator.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace
{

constexpr double kDegToRad = M_PI / 180.0;

constexpr int kSolNone    = 0;
constexpr int kSolSingle  = 1;
constexpr int kSolPsrdiff = 2;
constexpr int kSolFloat   = 3;
constexpr int kSolInt     = 4;

int fnNavPvtSol(int fix, int flags)
{
    if ((fix == 3) && (flags & 0x01))
    {
        if (flags & 0x02)
        {
            uint8_t carr = static_cast<uint8_t>(flags & 0xc0);
            if (carr == 0x40) return kSolFloat;
            if (carr == 0x80) return kSolInt;
            return kSolPsrdiff;
        }
        return kSolSingle;
    }
    return kSolNone;
}

int fnNavRelposnedSol(int flags)
{
    if (flags & 0x01)
    {
        const int req = 0x20 | 0x02 | 0x04 | 0x100;
        if ((flags & req) == req)
        {
            uint8_t carr = static_cast<uint8_t>(flags & 0x18);
            if (carr == 0x08) return kSolFloat;
            if (carr == 0x10) return kSolInt;
            return kSolPsrdiff;
        }
        return kSolSingle;
    }
    return kSolNone;
}

int fnNovSolStatus(int sol, int pos)
{
    if (sol != 0)
    {
        return kSolNone;
    }
    switch (pos)
    {
    case 0:
    case 72:
        return kSolNone;
    case 1:
    case 2:
    case 8:
    case 16:
    case 19:
    case 70:
    case 71:
        return kSolSingle;
    case 17:
    case 18:
    case 52:
    case 53:
    case 54:
    case 68:
    case 73:
    case 77:
    case 80:
        return kSolPsrdiff;
    case 4:
    case 5:
    case 6:
    case 32:
    case 33:
    case 34:
    case 55:
    case 69:
    case 74:
    case 78:
    case 79:
        return kSolFloat;
    case 48:
    case 49:
    case 50:
    case 51:
    case 56:
        return kSolInt;
    default:
        return kSolNone;
    }
}

int fnW2rPostRtkSol(int q)
{
    switch (q)
    {
    case 1: return kSolInt;
    case 2: return kSolFloat;
    case 3: return kSolPsrdiff;
    case 4: return kSolSingle;
    default: return kSolNone;
    }
}

int fnSbfSol(int mode)
{
    switch (mode & 0x0f)
    {
    case 1:  return kSolSingle;
    case 2:  return kSolPsrdiff;
    case 3:  return kSolSingle;
    case 4:  return kSolInt;
    case 5:  return kSolFloat;
    case 6:  return kSolPsrdiff;
    case 7:  return kSolInt;
    case 8:  return kSolFloat;
    case 10: return kSolSingle;
    default: return kSolNone;
    }
}

int fnSbfAuxantSol(int err, int ambType)
{
    if (err == 0)
    {
        if (ambType == 0) return kSolInt;
        if (ambType == 1) return kSolFloat;
    }
    return kSolNone;
}

int fnRtcm30(int q)
{
    uint32_t a = static_cast<uint32_t>(q);
    uint32_t b = ((a & 0x000000ffu) << 24) |
                 ((a & 0x0000ff00u) << 8)  |
                 ((a & 0x00ff0000u) >> 8)  |
                 ((a & 0xff000000u) >> 24);
    return static_cast<int>((b >> 2) & 0x3fffffffu);
}

double fnEnuYawDeg(double nedYawDeg)
{
    double y = 90.0 - nedYawDeg;
    if (y > 180.0) y -= 360.0;
    else if (y < -180.0) y += 360.0;
    return y;
}

double fnEnuYawRad(double nedYawRad)
{
    double y = M_PI_2 - nedYawRad;
    if (y > M_PI) y -= M_PI * 2.0;
    else if (y < -M_PI) y += M_PI * 2.0;
    return y;
}

double fnRawimusxDang(int type, double gyro)
{
    double sf = 0.0;
    if (type == 31) sf = 720.0 * std::pow(2.0, -31.0) * kDegToRad;
    else if (type == 58) sf = std::pow(2.0, -33.0);
    return sf * gyro;
}

double fnRawimusxDvel(int type, double acel)
{
    double sf = 0.0;
    if (type == 31) sf = 200.0 * std::pow(2.0, -31.0);
    else if (type == 58) sf = std::pow(2.0, -29.0);
    return sf * acel;
}

int32_t fnIcm42688Extend20(uint16_t d16, uint8_t d4)
{
    uint32_t x = (static_cast<uint32_t>(d16) << 4) | static_cast<uint32_t>(d4 & 0x0f);
    if (d16 & 0x8000)
    {
        x |= 0xfff00000u;
    }
    return static_cast<int32_t>(x);
}

double fnSwapF32(double v)
{
    float f = static_cast<float>(v);
    uint8_t src[4];
    uint8_t dst[4];
    std::memcpy(src, &f, 4);
    dst[0] = src[3];
    dst[1] = src[2];
    dst[2] = src[1];
    dst[3] = src[0];
    float out = 0.0f;
    std::memcpy(&out, dst, 4);
    return static_cast<double>(out);
}

double fnSwapI16(double v)
{
    int16_t s = static_cast<int16_t>(v);
    uint8_t src[2];
    uint8_t dst[2];
    std::memcpy(src, &s, 2);
    dst[0] = src[1];
    dst[1] = src[0];
    int16_t out = 0;
    std::memcpy(&out, dst, 2);
    return static_cast<double>(out);
}

void fnNovToEnu(double rollNov, double pitchNov, double azNov,
                double& rollEnu, double& pitchEnu, double& yawEnu)
{
    const double cr = std::cos(rollNov * kDegToRad);
    const double cp = std::cos(pitchNov * kDegToRad);
    const double cy = std::cos(azNov * kDegToRad);
    const double sr = std::sin(rollNov * kDegToRad);
    const double sp = std::sin(pitchNov * kDegToRad);
    const double sy = std::sin(azNov * kDegToRad);

    double dcm[9];
    dcm[0] = -cp * sy;
    dcm[1] = -(-sr * sp * sy + cr * cy);
    dcm[2] = cr * sp * sy + sr * cy;
    dcm[3] = cp * cy;
    dcm[4] = -(sr * sp * cy + cr * sy);
    dcm[5] = -cr * sp * cy + sr * sy;
    dcm[6] = sp;
    dcm[7] = -(-sr * cp);
    dcm[8] = cr * cp;

    rollEnu  = std::atan2(dcm[7], dcm[8]) / kDegToRad;
    pitchEnu = -std::atan2(dcm[6], std::sqrt(std::max(0.0, 1.0 - dcm[6] * dcm[6]))) / kDegToRad;
    yawEnu   = std::atan2(dcm[3], -dcm[0]) / kDegToRad;
}

enum class tokenKind
{
    endOfInput,
    number,
    identifier,
    stringLit,
    plus,
    minus,
    star,
    slash,
    percent,
    amp,
    pipe,
    caret,
    tilde,
    bang,
    shl,
    shr,
    eq,
    neq,
    lt,
    le,
    gt,
    ge,
    land,
    lor,
    question,
    colon,
    lParen,
    rParen,
    comma
};

struct token
{
    tokenKind kind = tokenKind::endOfInput;
    std::string text;
    double numValue = 0.0;
};

std::vector<token> tokenize(const std::string& src, std::string* errOut)
{
    std::vector<token> out;
    size_t i = 0;
    const size_t n = src.size();

    while (i < n)
    {
        if (std::isspace(static_cast<unsigned char>(src[i])))
        {
            ++i;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(src[i])) ||
            (src[i] == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(src[i + 1]))))
        {
            size_t start = i;
            if (src[i] == '0' && i + 1 < n && (src[i + 1] == 'x' || src[i + 1] == 'X'))
            {
                i += 2;
                while (i < n && std::isxdigit(static_cast<unsigned char>(src[i])))
                {
                    ++i;
                }
                std::string hexStr = src.substr(start, i - start);
                token tk;
                tk.kind = tokenKind::number;
                tk.text = hexStr;
                tk.numValue = static_cast<double>(std::stoull(hexStr, nullptr, 16));
                out.push_back(tk);
            }
            else
            {
                while (i < n && (std::isdigit(static_cast<unsigned char>(src[i])) || src[i] == '.'))
                {
                    ++i;
                }
                if (i < n && (src[i] == 'e' || src[i] == 'E'))
                {
                    ++i;
                    if (i < n && (src[i] == '+' || src[i] == '-'))
                    {
                        ++i;
                    }
                    while (i < n && std::isdigit(static_cast<unsigned char>(src[i])))
                    {
                        ++i;
                    }
                }
                while (i < n && (src[i] == 'f' || src[i] == 'F' || src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L'))
                {
                    ++i;
                }
                std::string numStr = src.substr(start, i - start);
                token tk;
                tk.kind = tokenKind::number;
                tk.text = numStr;
                tk.numValue = std::stod(numStr);
                out.push_back(tk);
            }
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(src[i])) || src[i] == '_')
        {
            size_t start = i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(src[i])) || src[i] == '_'))
            {
                ++i;
            }
            token tk;
            tk.kind = tokenKind::identifier;
            tk.text = src.substr(start, i - start);
            out.push_back(tk);
            continue;
        }
        if (src[i] == '"' || src[i] == '\'')
        {
            char quote = src[i++];
            std::string s;
            while (i < n && src[i] != quote)
            {
                if (src[i] == '\\' && i + 1 < n)
                {
                    ++i;
                }
                s.push_back(src[i++]);
            }
            if (i < n) ++i;
            token tk;
            tk.kind = tokenKind::stringLit;
            tk.text = s;
            out.push_back(tk);
            continue;
        }

        // Two-character operators
        if (i + 1 < n)
        {
            std::string two = src.substr(i, 2);
            if (two == "<<") { out.push_back({tokenKind::shl, two, 0.0}); i += 2; continue; }
            if (two == ">>") { out.push_back({tokenKind::shr, two, 0.0}); i += 2; continue; }
            if (two == "==") { out.push_back({tokenKind::eq, two, 0.0}); i += 2; continue; }
            if (two == "!=") { out.push_back({tokenKind::neq, two, 0.0}); i += 2; continue; }
            if (two == "<=") { out.push_back({tokenKind::le, two, 0.0}); i += 2; continue; }
            if (two == ">=") { out.push_back({tokenKind::ge, two, 0.0}); i += 2; continue; }
            if (two == "&&") { out.push_back({tokenKind::land, two, 0.0}); i += 2; continue; }
            if (two == "||") { out.push_back({tokenKind::lor, two, 0.0}); i += 2; continue; }
        }

        char c = src[i++];
        switch (c)
        {
        case '+': out.push_back({tokenKind::plus, "+", 0.0}); break;
        case '-': out.push_back({tokenKind::minus, "-", 0.0}); break;
        case '*': out.push_back({tokenKind::star, "*", 0.0}); break;
        case '/': out.push_back({tokenKind::slash, "/", 0.0}); break;
        case '%': out.push_back({tokenKind::percent, "%", 0.0}); break;
        case '&': out.push_back({tokenKind::amp, "&", 0.0}); break;
        case '|': out.push_back({tokenKind::pipe, "|", 0.0}); break;
        case '^': out.push_back({tokenKind::caret, "^", 0.0}); break;
        case '~': out.push_back({tokenKind::tilde, "~", 0.0}); break;
        case '!': out.push_back({tokenKind::bang, "!", 0.0}); break;
        case '<': out.push_back({tokenKind::lt, "<", 0.0}); break;
        case '>': out.push_back({tokenKind::gt, ">", 0.0}); break;
        case '?': out.push_back({tokenKind::question, "?", 0.0}); break;
        case ':': out.push_back({tokenKind::colon, ":", 0.0}); break;
        case '(': out.push_back({tokenKind::lParen, "(", 0.0}); break;
        case ')': out.push_back({tokenKind::rParen, ")", 0.0}); break;
        case ',': out.push_back({tokenKind::comma, ",", 0.0}); break;
        default:
            if (errOut) *errOut = std::string("Unexpected character: ") + c;
            return {};
        }
    }
    out.push_back({tokenKind::endOfInput, "", 0.0});
    return out;
}

bool isCastTypeName(const std::string& s)
{
    return s == "int" || s == "double" || s == "float" ||
           s == "int8_t" || s == "uint8_t" || s == "int16_t" || s == "uint16_t" ||
           s == "int32_t" || s == "uint32_t" || s == "int64_t" || s == "uint64_t";
}

} // namespace

struct exprNode
{
    enum class kind
    {
        number,
        stringLit,
        variable,
        unary,
        cast,
        binary,
        ternary,
        call
    };

    kind nodeKind = kind::number;
    double numVal = 0.0;
    std::string textVal;
    tokenKind op = tokenKind::endOfInput;
    std::unique_ptr<exprNode> a;
    std::unique_ptr<exprNode> b;
    std::unique_ptr<exprNode> c;
    std::vector<std::unique_ptr<exprNode>> args;
};

namespace
{

class exprParser
{
public:
    explicit exprParser(const std::vector<token>& tokens)
        : tokens_(tokens), pos_(0)
    {
    }

    std::unique_ptr<exprNode> parse(std::string* errOut)
    {
        errOut_ = errOut;
        auto node = parseTernary();
        if (!node)
        {
            return nullptr;
        }
        if (peek().kind != tokenKind::endOfInput)
        {
            setError("Unexpected trailing token: " + peek().text);
            return nullptr;
        }
        return node;
    }

private:
    const token& peek(size_t offset = 0) const
    {
        if (pos_ + offset >= tokens_.size())
        {
            return tokens_.back();
        }
        return tokens_[pos_ + offset];
    }

    const token& advance()
    {
        const token& t = peek();
        if (pos_ + 1 < tokens_.size())
        {
            ++pos_;
        }
        return t;
    }

    bool match(tokenKind k)
    {
        if (peek().kind == k)
        {
            advance();
            return true;
        }
        return false;
    }

    void setError(const std::string& msg)
    {
        if (errOut_ && errOut_->empty())
        {
            *errOut_ = msg;
        }
    }

    std::unique_ptr<exprNode> makeBinary(tokenKind op, std::unique_ptr<exprNode> lhs, std::unique_ptr<exprNode> rhs)
    {
        auto node = std::make_unique<exprNode>();
        node->nodeKind = exprNode::kind::binary;
        node->op = op;
        node->a = std::move(lhs);
        node->b = std::move(rhs);
        return node;
    }

    std::unique_ptr<exprNode> parseTernary()
    {
        auto cond = parseLogicalOr();
        if (!cond) return nullptr;
        if (match(tokenKind::question))
        {
            auto tBranch = parseTernary();
            if (!tBranch) return nullptr;
            if (!match(tokenKind::colon))
            {
                setError("Expected ':' in ternary expression");
                return nullptr;
            }
            auto fBranch = parseTernary();
            if (!fBranch) return nullptr;
            auto node = std::make_unique<exprNode>();
            node->nodeKind = exprNode::kind::ternary;
            node->a = std::move(cond);
            node->b = std::move(tBranch);
            node->c = std::move(fBranch);
            return node;
        }
        return cond;
    }

    std::unique_ptr<exprNode> parseLogicalOr()
    {
        auto lhs = parseLogicalAnd();
        while (lhs && match(tokenKind::lor))
        {
            auto rhs = parseLogicalAnd();
            if (!rhs) return nullptr;
            lhs = makeBinary(tokenKind::lor, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseLogicalAnd()
    {
        auto lhs = parseBitOr();
        while (lhs && match(tokenKind::land))
        {
            auto rhs = parseBitOr();
            if (!rhs) return nullptr;
            lhs = makeBinary(tokenKind::land, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseBitOr()
    {
        auto lhs = parseBitXor();
        while (lhs && match(tokenKind::pipe))
        {
            auto rhs = parseBitXor();
            if (!rhs) return nullptr;
            lhs = makeBinary(tokenKind::pipe, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseBitXor()
    {
        auto lhs = parseBitAnd();
        while (lhs && match(tokenKind::caret))
        {
            auto rhs = parseBitAnd();
            if (!rhs) return nullptr;
            lhs = makeBinary(tokenKind::caret, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseBitAnd()
    {
        auto lhs = parseEquality();
        while (lhs && match(tokenKind::amp))
        {
            auto rhs = parseEquality();
            if (!rhs) return nullptr;
            lhs = makeBinary(tokenKind::amp, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseEquality()
    {
        auto lhs = parseComparison();
        while (lhs && (peek().kind == tokenKind::eq || peek().kind == tokenKind::neq))
        {
            tokenKind op = advance().kind;
            auto rhs = parseComparison();
            if (!rhs) return nullptr;
            lhs = makeBinary(op, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseComparison()
    {
        auto lhs = parseShift();
        while (lhs && (peek().kind == tokenKind::lt || peek().kind == tokenKind::le ||
                       peek().kind == tokenKind::gt || peek().kind == tokenKind::ge))
        {
            tokenKind op = advance().kind;
            auto rhs = parseShift();
            if (!rhs) return nullptr;
            lhs = makeBinary(op, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseShift()
    {
        auto lhs = parseAdditive();
        while (lhs && (peek().kind == tokenKind::shl || peek().kind == tokenKind::shr))
        {
            tokenKind op = advance().kind;
            auto rhs = parseAdditive();
            if (!rhs) return nullptr;
            lhs = makeBinary(op, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseAdditive()
    {
        auto lhs = parseMultiplicative();
        while (lhs && (peek().kind == tokenKind::plus || peek().kind == tokenKind::minus))
        {
            tokenKind op = advance().kind;
            auto rhs = parseMultiplicative();
            if (!rhs) return nullptr;
            lhs = makeBinary(op, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseMultiplicative()
    {
        auto lhs = parseUnary();
        while (lhs && (peek().kind == tokenKind::star || peek().kind == tokenKind::slash || peek().kind == tokenKind::percent))
        {
            tokenKind op = advance().kind;
            auto rhs = parseUnary();
            if (!rhs) return nullptr;
            lhs = makeBinary(op, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<exprNode> parseUnary()
    {
        // C-style cast: (type)expr
        if (peek().kind == tokenKind::lParen &&
            peek(1).kind == tokenKind::identifier &&
            isCastTypeName(peek(1).text) &&
            peek(2).kind == tokenKind::rParen)
        {
            advance(); // (
            std::string typeName = advance().text;
            advance(); // )
            auto inner = parseUnary();
            if (!inner) return nullptr;
            auto node = std::make_unique<exprNode>();
            node->nodeKind = exprNode::kind::cast;
            node->textVal = typeName;
            node->a = std::move(inner);
            return node;
        }

        if (peek().kind == tokenKind::plus || peek().kind == tokenKind::minus ||
            peek().kind == tokenKind::bang || peek().kind == tokenKind::tilde)
        {
            tokenKind op = advance().kind;
            auto inner = parseUnary();
            if (!inner) return nullptr;
            auto node = std::make_unique<exprNode>();
            node->nodeKind = exprNode::kind::unary;
            node->op = op;
            node->a = std::move(inner);
            return node;
        }

        return parsePrimary();
    }

    std::unique_ptr<exprNode> parsePrimary()
    {
        if (peek().kind == tokenKind::number)
        {
            auto node = std::make_unique<exprNode>();
            node->nodeKind = exprNode::kind::number;
            node->numVal = advance().numValue;
            return node;
        }
        if (peek().kind == tokenKind::stringLit)
        {
            auto node = std::make_unique<exprNode>();
            node->nodeKind = exprNode::kind::stringLit;
            node->textVal = advance().text;
            return node;
        }
        if (peek().kind == tokenKind::identifier)
        {
            std::string name = advance().text;
            if (match(tokenKind::lParen))
            {
                auto node = std::make_unique<exprNode>();
                node->nodeKind = exprNode::kind::call;
                node->textVal = name;
                if (peek().kind != tokenKind::rParen)
                {
                    for (;;)
                    {
                        auto arg = parseTernary();
                        if (!arg) return nullptr;
                        node->args.push_back(std::move(arg));
                        if (!match(tokenKind::comma))
                        {
                            break;
                        }
                    }
                }
                if (!match(tokenKind::rParen))
                {
                    setError("Expected ')' after function arguments");
                    return nullptr;
                }
                return node;
            }
            auto node = std::make_unique<exprNode>();
            node->nodeKind = exprNode::kind::variable;
            node->textVal = name;
            return node;
        }
        if (match(tokenKind::lParen))
        {
            auto inner = parseTernary();
            if (!inner) return nullptr;
            if (!match(tokenKind::rParen))
            {
                setError("Expected ')'");
                return nullptr;
            }
            return inner;
        }
        setError("Unexpected token: " + peek().text);
        return nullptr;
    }

    const std::vector<token>& tokens_;
    size_t pos_;
    std::string* errOut_ = nullptr;
};

exprValue evalNode(const exprNode* node, const exprContext& ctx)
{
    if (!node)
    {
        return exprValue::fromNumber(0.0);
    }

    switch (node->nodeKind)
    {
    case exprNode::kind::number:
        return exprValue::fromNumber(node->numVal);

    case exprNode::kind::stringLit:
        return exprValue::fromString(node->textVal);

    case exprNode::kind::variable:
    {
        if (node->textVal == "length")
        {
            return exprValue::fromNumber(static_cast<double>(ctx.rawLength));
        }
        if (node->textVal == "M_PI")
        {
            return exprValue::fromNumber(M_PI);
        }
        if (ctx.variables)
        {
            auto it = ctx.variables->find(node->textVal);
            if (it != ctx.variables->end())
            {
                return it->second;
            }
        }
        return exprValue::fromNumber(0.0);
    }

    case exprNode::kind::unary:
    {
        double v = evalNode(node->a.get(), ctx).number;
        switch (node->op)
        {
        case tokenKind::plus:  return exprValue::fromNumber(+v);
        case tokenKind::minus: return exprValue::fromNumber(-v);
        case tokenKind::bang:  return exprValue::fromNumber((v == 0.0) ? 1.0 : 0.0);
        case tokenKind::tilde: return exprValue::fromNumber(static_cast<double>(~static_cast<int64_t>(v)));
        default: return exprValue::fromNumber(v);
        }
    }

    case exprNode::kind::cast:
    {
        double v = evalNode(node->a.get(), ctx).number;
        const std::string& t = node->textVal;
        if (t == "int" || t == "int32_t") return exprValue::fromNumber(static_cast<double>(static_cast<int32_t>(v)));
        if (t == "uint32_t") return exprValue::fromNumber(static_cast<double>(static_cast<uint32_t>(v)));
        if (t == "int16_t") return exprValue::fromNumber(static_cast<double>(static_cast<int16_t>(v)));
        if (t == "uint16_t") return exprValue::fromNumber(static_cast<double>(static_cast<uint16_t>(v)));
        if (t == "int8_t") return exprValue::fromNumber(static_cast<double>(static_cast<int8_t>(v)));
        if (t == "uint8_t") return exprValue::fromNumber(static_cast<double>(static_cast<uint8_t>(v)));
        if (t == "int64_t") return exprValue::fromNumber(static_cast<double>(static_cast<int64_t>(v)));
        if (t == "uint64_t") return exprValue::fromNumber(static_cast<double>(static_cast<uint64_t>(v)));
        if (t == "float") return exprValue::fromNumber(static_cast<double>(static_cast<float>(v)));
        return exprValue::fromNumber(v);
    }

    case exprNode::kind::ternary:
    {
        double cond = evalNode(node->a.get(), ctx).number;
        return (cond != 0.0) ? evalNode(node->b.get(), ctx) : evalNode(node->c.get(), ctx);
    }

    case exprNode::kind::binary:
    {
        if (node->op == tokenKind::land)
        {
            double l = evalNode(node->a.get(), ctx).number;
            if (l == 0.0) return exprValue::fromNumber(0.0);
            double r = evalNode(node->b.get(), ctx).number;
            return exprValue::fromNumber((r != 0.0) ? 1.0 : 0.0);
        }
        if (node->op == tokenKind::lor)
        {
            double l = evalNode(node->a.get(), ctx).number;
            if (l != 0.0) return exprValue::fromNumber(1.0);
            double r = evalNode(node->b.get(), ctx).number;
            return exprValue::fromNumber((r != 0.0) ? 1.0 : 0.0);
        }

        double l = evalNode(node->a.get(), ctx).number;
        double r = evalNode(node->b.get(), ctx).number;
        switch (node->op)
        {
        case tokenKind::plus:    return exprValue::fromNumber(l + r);
        case tokenKind::minus:   return exprValue::fromNumber(l - r);
        case tokenKind::star:    return exprValue::fromNumber(l * r);
        case tokenKind::slash:   return exprValue::fromNumber((r != 0.0) ? (l / r) : 0.0);
        case tokenKind::percent: return exprValue::fromNumber((static_cast<int64_t>(r) != 0) ? static_cast<double>(static_cast<int64_t>(l) % static_cast<int64_t>(r)) : 0.0);
        case tokenKind::amp:     return exprValue::fromNumber(static_cast<double>(static_cast<int64_t>(l) & static_cast<int64_t>(r)));
        case tokenKind::pipe:    return exprValue::fromNumber(static_cast<double>(static_cast<int64_t>(l) | static_cast<int64_t>(r)));
        case tokenKind::caret:   return exprValue::fromNumber(static_cast<double>(static_cast<int64_t>(l) ^ static_cast<int64_t>(r)));
        case tokenKind::shl:     return exprValue::fromNumber(static_cast<double>(static_cast<uint64_t>(l) << static_cast<int>(r)));
        case tokenKind::shr:     return exprValue::fromNumber(static_cast<double>(static_cast<uint64_t>(l) >> static_cast<int>(r)));
        case tokenKind::eq:      return exprValue::fromNumber((l == r) ? 1.0 : 0.0);
        case tokenKind::neq:     return exprValue::fromNumber((l != r) ? 1.0 : 0.0);
        case tokenKind::lt:      return exprValue::fromNumber((l < r) ? 1.0 : 0.0);
        case tokenKind::le:      return exprValue::fromNumber((l <= r) ? 1.0 : 0.0);
        case tokenKind::gt:      return exprValue::fromNumber((l > r) ? 1.0 : 0.0);
        case tokenKind::ge:      return exprValue::fromNumber((l >= r) ? 1.0 : 0.0);
        default:                 return exprValue::fromNumber(0.0);
        }
    }

    case exprNode::kind::call:
    {
        std::vector<exprValue> vals;
        vals.reserve(node->args.size());
        for (const auto& arg : node->args)
        {
            vals.push_back(evalNode(arg.get(), ctx));
        }
        auto argNum = [&](size_t idx) -> double
        {
            return (idx < vals.size()) ? vals[idx].number : 0.0;
        };

        const std::string& fn = node->textVal;
        if (fn == "sqrt")  return exprValue::fromNumber(std::sqrt(std::max(0.0, argNum(0))));
        if (fn == "fmod")  return exprValue::fromNumber((argNum(1) != 0.0) ? std::fmod(argNum(0), argNum(1)) : 0.0);
        if (fn == "pow")   return exprValue::fromNumber(std::pow(argNum(0), argNum(1)));
        if (fn == "abs" || fn == "fabs") return exprValue::fromNumber(std::fabs(argNum(0)));
        if (fn == "sin")   return exprValue::fromNumber(std::sin(argNum(0)));
        if (fn == "cos")   return exprValue::fromNumber(std::cos(argNum(0)));
        if (fn == "tan")   return exprValue::fromNumber(std::tan(argNum(0)));
        if (fn == "atan2") return exprValue::fromNumber(std::atan2(argNum(0), argNum(1)));
        if (fn == "floor") return exprValue::fromNumber(std::floor(argNum(0)));
        if (fn == "ceil")  return exprValue::fromNumber(std::ceil(argNum(0)));
        if (fn == "round") return exprValue::fromNumber(std::round(argNum(0)));
        if (fn == "min")   return exprValue::fromNumber(std::min(argNum(0), argNum(1)));
        if (fn == "max")   return exprValue::fromNumber(std::max(argNum(0), argNum(1)));

        if (fn == "ascii")
        {
            int off = static_cast<int>(argNum(0));
            int len = static_cast<int>(argNum(1));
            if (!ctx.raw || off < 0 || len <= 0)
            {
                return exprValue::fromString("");
            }
            size_t start = static_cast<size_t>(off);
            if (start >= ctx.rawLength)
            {
                return exprValue::fromString("");
            }
            size_t avail = std::min(static_cast<size_t>(len), ctx.rawLength - start);
            std::string s(reinterpret_cast<const char*>(ctx.raw + start), avail);
            // Trim trailing NULs
            while (!s.empty() && s.back() == '\0')
            {
                s.pop_back();
            }
            return exprValue::fromString(s);
        }

        // Protocol-specific built-in functions
        if (fn == "nav_pvt_sol")       return exprValue::fromNumber(fnNavPvtSol(static_cast<int>(argNum(0)), static_cast<int>(argNum(1))));
        if (fn == "nav_relposned_sol") return exprValue::fromNumber(fnNavRelposnedSol(static_cast<int>(argNum(0))));
        if (fn == "nov_sol_status")    return exprValue::fromNumber(fnNovSolStatus(static_cast<int>(argNum(0)), static_cast<int>(argNum(1))));
        if (fn == "w2r_post_rtk_sol")  return exprValue::fromNumber(fnW2rPostRtkSol(static_cast<int>(argNum(0))));
        if (fn == "sbf_sol")           return exprValue::fromNumber(fnSbfSol(static_cast<int>(argNum(0))));
        if (fn == "sbf_auxant_sol")    return exprValue::fromNumber(fnSbfAuxantSol(static_cast<int>(argNum(0)), static_cast<int>(argNum(1))));
        if (fn == "rtcm30")            return exprValue::fromNumber(fnRtcm30(static_cast<int>(argNum(0))));
        if (fn == "enu_yaw_deg")       return exprValue::fromNumber(fnEnuYawDeg(argNum(0)));
        if (fn == "enu_yaw_rad")       return exprValue::fromNumber(fnEnuYawRad(argNum(0)));
        if (fn == "rawimusx_dang")     return exprValue::fromNumber(fnRawimusxDang(static_cast<int>(argNum(0)), argNum(1)));
        if (fn == "rawimusx_dvel")     return exprValue::fromNumber(fnRawimusxDvel(static_cast<int>(argNum(0)), argNum(1)));
        if (fn == "icm42688_extend20") return exprValue::fromNumber(fnIcm42688Extend20(static_cast<uint16_t>(argNum(0)), static_cast<uint8_t>(argNum(1))));
        if (fn == "swap_f32")          return exprValue::fromNumber(fnSwapF32(argNum(0)));
        if (fn == "swap_i16")          return exprValue::fromNumber(fnSwapI16(argNum(0)));
        if (fn == "tlg_bmpraw_temp")   return exprValue::fromNumber(argNum(0) + argNum(1) * 256.0);
        if (fn == "tlg_bmpraw_pres")   return exprValue::fromNumber(argNum(0) + argNum(1) * 256.0 + argNum(2) * 65536.0);
        if (fn == "nov_to_enu_roll" || fn == "nov_to_enu_pitch" || fn == "nov_to_enu_yaw")
        {
            double r = 0.0, p = 0.0, y = 0.0;
            fnNovToEnu(argNum(0), argNum(1), argNum(2), r, p, y);
            if (fn == "nov_to_enu_roll")  return exprValue::fromNumber(r);
            if (fn == "nov_to_enu_pitch") return exprValue::fromNumber(p);
            return exprValue::fromNumber(y);
        }

        return exprValue::fromNumber(0.0);
    }
    }
    return exprValue::fromNumber(0.0);
}

} // namespace

compiledExpression::compiledExpression() = default;
compiledExpression::~compiledExpression() = default;
compiledExpression::compiledExpression(compiledExpression&& other) noexcept = default;
compiledExpression& compiledExpression::operator=(compiledExpression&& other) noexcept = default;

bool compiledExpression::compile(const std::string& source, std::string* errorOut)
{
    root_.reset();
    if (errorOut)
    {
        errorOut->clear();
    }
    auto tokens = tokenize(source, errorOut);
    if (tokens.empty())
    {
        return false;
    }
    exprParser parser(tokens);
    root_ = parser.parse(errorOut);
    return root_ != nullptr;
}

bool compiledExpression::isValid() const
{
    return root_ != nullptr;
}

exprValue compiledExpression::evaluate(const exprContext& ctx) const
{
    if (!root_)
    {
        return exprValue::fromNumber(0.0);
    }
    return evalNode(root_.get(), ctx);
}
