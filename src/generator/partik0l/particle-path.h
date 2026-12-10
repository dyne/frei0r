#ifndef PARTIK0L_PARTICLE_PATH_H
#define PARTIK0L_PARTICLE_PATH_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <string>

namespace {

class ParticlePath {
public:
  bool prepare(const std::string& text) {
    if (text.size() > cached_text.size())
      return false;
    if (text.size() == cached_size &&
        std::equal(text.begin(), text.end(), cached_text.begin()))
      return valid;

    cached_size = text.size();
    std::copy(text.begin(), text.end(), cached_text.begin());
    x.count = y.count = 0;
    Parser parser(text.c_str());
    valid = parser.expression(x) && parser.consume(';') &&
            parser.expression(y) && parser.finished();
    return valid;
  }

  bool sample(double angle, double time, double& px, double& py) const {
    return valid && x.evaluate(angle, time, px) && y.evaluate(angle, time, py);
  }

private:
  enum class Op {
    number, angle, time, add, sub, mul, div, neg,
    sin, cos, tan, atan2, abs, sqrt, floor, fract, pow,
    min, max, clamp, mix, smoothstep
  };

  struct Instruction {
    Op op;
    double value;
  };

  // Postfix evaluation uses a fixed stack. The parser emits one result for
  // each operand before an operator and only publishes complete expressions.
  struct Program {
    static constexpr std::size_t capacity = 128;
    std::array<Instruction, capacity> code;
    std::size_t count = 0;

    bool append(Op op, double value = 0.0) {
      if (count == code.size())
        return false;
      code[count++] = {op, value};
      return true;
    }

    bool evaluate(double angle, double time, double& result) const {
      std::array<double, capacity> stack;
      std::size_t size = 0;
      for (std::size_t i = 0; i < count; ++i) {
        switch (code[i].op) {
        case Op::number: stack[size++] = code[i].value; break;
        case Op::angle: stack[size++] = angle; break;
        case Op::time: stack[size++] = time; break;
        case Op::add: --size; stack[size - 1] += stack[size]; break;
        case Op::sub: --size; stack[size - 1] -= stack[size]; break;
        case Op::mul: --size; stack[size - 1] *= stack[size]; break;
        case Op::div:
          if (stack[--size] == 0.0)
            return false;
          stack[size - 1] /= stack[size];
          break;
        case Op::neg: stack[size - 1] = -stack[size - 1]; break;
        case Op::sin: stack[size - 1] = std::sin(stack[size - 1]); break;
        case Op::cos: stack[size - 1] = std::cos(stack[size - 1]); break;
        case Op::tan: stack[size - 1] = std::tan(stack[size - 1]); break;
        case Op::atan2:
          --size;
          stack[size - 1] = std::atan2(stack[size - 1], stack[size]);
          break;
        case Op::abs: stack[size - 1] = std::abs(stack[size - 1]); break;
        case Op::sqrt:
          if (stack[size - 1] < 0.0)
            return false;
          stack[size - 1] = std::sqrt(stack[size - 1]);
          break;
        case Op::floor: stack[size - 1] = std::floor(stack[size - 1]); break;
        case Op::fract:
          stack[size - 1] -= std::floor(stack[size - 1]);
          break;
        case Op::pow:
          --size;
          stack[size - 1] = std::pow(stack[size - 1], stack[size]);
          break;
        case Op::min:
          --size;
          stack[size - 1] = std::min(stack[size - 1], stack[size]);
          break;
        case Op::max:
          --size;
          stack[size - 1] = std::max(stack[size - 1], stack[size]);
          break;
        case Op::clamp: {
          const double hi = stack[--size];
          const double lo = stack[--size];
          if (hi < lo)
            return false;
          double& value = stack[size - 1];
          value = std::max(lo, std::min(value, hi));
          break;
        }
        case Op::mix: {
          const double weight = stack[--size];
          const double to = stack[--size];
          double& from = stack[size - 1];
          from = (1.0 - weight) * from + weight * to;
          break;
        }
        case Op::smoothstep: {
          const double value = stack[--size];
          const double hi = stack[--size];
          double& lo = stack[size - 1];
          if (hi <= lo)
            return false;
          if (value <= lo)
            lo = 0.0;
          else if (value >= hi)
            lo = 1.0;
          else {
            const double width = hi - lo;
            const double p = std::isfinite(width) ? (value - lo) / width :
              (0.5 * value - 0.5 * lo) / (0.5 * hi - 0.5 * lo);
            lo = p * p * (3.0 - 2.0 * p);
          }
          break;
        }
        }
        if (!std::isfinite(stack[size - 1]))
          return false;
      }
      result = stack[0];
      return true;
    }
  };

  class Parser {
  public:
    explicit Parser(const char* text) : cursor(text) {}

    bool expression(Program& program, unsigned int minimum = 1, unsigned int depth = 0) {
      if (!operand(program, depth))
        return false;
      for (;;) {
        skip_space();
        unsigned int precedence;
        Op op;
        switch (*cursor) {
        case '+': precedence = 1; op = Op::add; break;
        case '-': precedence = 1; op = Op::sub; break;
        case '*': precedence = 2; op = Op::mul; break;
        case '/': precedence = 2; op = Op::div; break;
        default: return true;
        }
        if (precedence < minimum)
          return true;
        ++cursor;
        if (!expression(program, precedence + 1, depth + 1) || !program.append(op))
          return false;
      }
    }

    bool consume(char token) {
      skip_space();
      if (*cursor != token)
        return false;
      ++cursor;
      return true;
    }

    bool finished() {
      skip_space();
      return *cursor == '\0';
    }

  private:
    void skip_space() {
      while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n')
        ++cursor;
    }

    bool consume_name(const char* name) {
      const auto length = std::strlen(name);
      if (std::strncmp(cursor, name, length) != 0)
        return false;
      const char next = cursor[length];
      if ((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') ||
          digit(next) || next == '_')
        return false;
      cursor += length;
      return true;
    }

    static bool digit(char value) {
      return value >= '0' && value <= '9';
    }

    bool number(Program& program) {
      const char* const start = cursor;
      double value = 0.0;
      while (digit(*cursor))
        value = value * 10.0 + (*cursor++ - '0');
      bool has_digits = cursor != start;
      if (*cursor == '.') {
        ++cursor;
        double place = 0.1;
        while (digit(*cursor)) {
          value += (*cursor++ - '0') * place;
          place *= 0.1;
          has_digits = true;
        }
      }
      return has_digits && std::isfinite(value) && program.append(Op::number, value);
    }

    bool operand(Program& program, unsigned int depth) {
      if (depth >= 32)
        return false;
      if (consume('+'))
        return operand(program, depth + 1);
      if (consume('-'))
        return operand(program, depth + 1) && program.append(Op::neg);
      if (consume('('))
        return expression(program, 1, depth + 1) && consume(')');
      if (consume_name("a"))
        return program.append(Op::angle);
      if (consume_name("t"))
        return program.append(Op::time);
      if (consume_name("pi"))
        return program.append(Op::number, 3.14159265358979323846);
      if (consume_name("tau"))
        return program.append(Op::number, 6.28318530717958647692);

      const struct { const char* name; Op op; unsigned int arity; } functions[] = {
        {"sin", Op::sin, 1}, {"cos", Op::cos, 1}, {"tan", Op::tan, 1},
        {"atan2", Op::atan2, 2}, {"abs", Op::abs, 1}, {"sqrt", Op::sqrt, 1},
        {"floor", Op::floor, 1}, {"fract", Op::fract, 1}, {"pow", Op::pow, 2},
        {"min", Op::min, 2}, {"max", Op::max, 2}, {"clamp", Op::clamp, 3},
        {"mix", Op::mix, 3}, {"smoothstep", Op::smoothstep, 3}
      };
      for (const auto& function : functions) {
        if (!consume_name(function.name))
          continue;
        char separator = '(';
        for (unsigned int i = 0; i < function.arity; ++i) {
          if (!consume(separator) || !expression(program, 1, depth + 1))
            return false;
          separator = ',';
        }
        return consume(')') && program.append(function.op);
      }
      return number(program);
    }

    const char* cursor;
  };

  std::array<char, 512> cached_text;
  std::size_t cached_size = 0;
  bool valid = false;
  Program x, y;
};

} // namespace

#endif
