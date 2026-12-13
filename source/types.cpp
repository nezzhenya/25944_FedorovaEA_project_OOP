#include "types.h"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
namespace rental {
Minute now() {
    return std::chrono::duration_cast<std::chrono::minutes>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
std::string date(Minute time) {
    if (time < 0 || time > lastMinute)
        throw Invalid("Дата вне допустимого диапазона.");
    std::time_t seconds = time * 60;
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &seconds))
        throw Invalid("Неверная дата.");
#else
    if (!localtime_r(&seconds, &local))
        throw Invalid("Неверная дата.");
#endif
    std::ostringstream result;
    result << std::put_time(&local, "%d.%m.%Y %H:%M");
    return result.str();
}
std::string clean(std::string s) {
    const std::size_t first = s.find_first_not_of(' ');
    if (first == std::string::npos)
        throw Invalid("Заполните все поля.");
    s = s.substr(first, s.find_last_not_of(' ') - first + 1);
    if (s.size() > 200)
        throw Invalid("Слишком длинное значение (до 200 байт).");
    for (unsigned char c : s)
        if (c < 32 || c == 127)
            throw Invalid("Недопустимый символ.");
    return s;
}
std::string phoneNumber(const std::string& value) {
    std::string digits;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (c >= '0' && c <= '9')
            digits += c;
        else if (!(i == 0 && c == '+') && std::string(" ()-").find(c) == std::string::npos)
            throw Invalid("Проверьте символы в номере телефона.");
    }
    if (digits.size() == 10)
        digits = "7" + digits;
    if (digits.size() != 11 || (digits[0] != '7' && digits[0] != '8'))
        throw Invalid("Введите российский номер из 10 или 11 цифр.");
    return "+7" + digits.substr(1);
}
} // namespace rental
