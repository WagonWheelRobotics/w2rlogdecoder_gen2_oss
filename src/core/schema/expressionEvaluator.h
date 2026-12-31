#ifndef EXPRESSION_EVALUATOR_H__
#define EXPRESSION_EVALUATOR_H__

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct exprValue
{
    bool isString = false;
    double number = 0.0;
    std::string text;

    static exprValue fromNumber(double v)
    {
        exprValue val;
        val.isString = false;
        val.number = v;
        return val;
    }

    static exprValue fromString(const std::string& s)
    {
        exprValue val;
        val.isString = true;
        val.text = s;
        return val;
    }
};

struct exprContext
{
    const std::unordered_map<std::string, exprValue>* variables = nullptr;
    const uint8_t* raw = nullptr;
    size_t rawLength = 0;
    size_t rawOffset = 0;
};

struct exprNode;

class compiledExpression
{
public:
    compiledExpression();
    ~compiledExpression();
    compiledExpression(compiledExpression&& other) noexcept;
    compiledExpression& operator=(compiledExpression&& other) noexcept;

    bool compile(const std::string& source, std::string* errorOut = nullptr);
    bool isValid() const;
    exprValue evaluate(const exprContext& ctx) const;

private:
    std::unique_ptr<exprNode> root_;
};

#endif // EXPRESSION_EVALUATOR_H__
