//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Методы для работы с TFT дисплеем //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

#ifndef CyberpunkTFT_h
#define CyberpunkTFT_h

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// БИБЛИОТЕКИ //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

#include <Adafruit_ST7735.h>							// TFT Дисплей
#include <Display_Fonts/Marske20RusEdit22.h>			// Шрифт для TFT дисплея с кириллицей (заранее подготовленный скриптом) - также подправлены ручками символы и их позиции, а $ и & заменены на другие особые
#include <Display_Fonts/Marske50RusEdit3.h>				// Шрифт для TFT дисплея с кириллицей (заранее подготовленный скриптом) - большой для времени
#include "TerminalSettings.h"                           // Настройки дисплея терминала

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ОБЪЯВЛЕНИЯ //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma region vars

Adafruit_ST7735 	tft(&SPI, TFT_PIN_CS, TFT_PIN_DC, TFT_PIN_RST);												// TFT Дисплей
uint16_t 			tftColorBack 									= 0;							// Цвет фона дисплея в формате RGB565 (разный на востоке и западе, определяется при запуске по константами TFT_COLOR_...)
uint16_t 			tftColorText 									= 0;							// Цвет текста дисплея в формате RGB565 (разный на востоке и западе, определяется при запуске по константами TFT_COLOR_...)
char* 				tftBalanceUnit									= TFT_BALANCE_UNIT_MONEY;		// Текущая единица измерения баланса в зависимости от стороны восток/запад
uint16_t 			tftFontHeight 									= 0;							// Типографская высота текущего шрифта
int16_t 			tftFontBase 									= 0;							// Смещение по вертикали верхней точки текста относительно baseline у текущего шрифта (base)

// Параметры используемых шрифтов
namespace TftFontsParameters {
	const uint16_t 	MARSKE_20_HEIGHT 								= 20;							// Высота текста
	const int16_t 	MARSKE_20_BASE 									= -16;							// Смещение верхней точки относительно baseline (в норме отрицательное число)
	const uint16_t 	MARSKE_50_HEIGHT 								= 50;							// Высота текста
	const int16_t 	MARSKE_50_BASE 									= -40;							// Смещение верхней точки относительно baseline (в норме отрицательное число)
}

// Экраны меню и требуемые им данные
namespace TftScreen {
	struct ConnectingNetwork {};						// Подключение к WiFi / Ethernet (только при запуске)
	struct ConnectingMySQL {};							// Подключение к БД (только при запуске)
	struct Main {};										// Главный экран с временем
	struct ReadOk {};									// Карты прочитана, выбор дальнейшего действия
	struct ErrReadCard {};								// Ошибка чтения карты
	struct ErrUserNotFound {};							// Ошибка при обращении к БД "пользователь не найден"
	struct Balance {									// Отображение имени и баланса
		String name = "< INIT >";						// Имя пользователя для отображения
		int32_t balance = -1;							// Баланс пользователя для отображения
	};
	struct TransAmount {};								// Перевод - ввод суммы
	struct ErrTransAmountIncorrect {};					// Перевод - введенная сумма перевода недопустима
	struct TransReceiverCard {};						// Перевод - ожидание карты получателя
	struct TransSuccess {};								// Перевод - выполнен
	struct ErrOperation {								// Ошибка запроса к БД
		String errCode = "";							// Конкретный код ошибки
	};
	struct ErrLink {};									// Ошибка связи с сетью / БД
	struct StartupOk {};								// Запуск устройства успешно завершен
	struct Test {};										// Для тестирования
	struct ErrTransZero {};								// Ошибка при переводе "недостаточно средств"
	struct ErrTransOverflow {};							// Ошибка при переводе "переполнение получателя"
	struct ErrReadCardIdEmpty {};						// Ошибка чтения карты - у карты cardId = 0
	struct ErrTransResultUnknown {};					// Ошибка при переводе, неизвестно выполнился ли перевод или нет
}

// Экраны меню для переменной tftActualScreen
enum class TftActualScreen: uint8_t {
    CONNECTING_NETWORK,	
	CONNECTING_MYSQL,										
    MAIN,												
    READ_OK,											
    ERR_READ_CARD,										
    ERR_USER_NOT_FOUND,									
    BALANCE,											
    TRANS_AMOUNT,										
    ERR_TRANS_AMOUNT_INCORRECT,							
	TRANS_RECEIVER_CARD,								
	TRANS_SUCCESS,										
	ERR_OPERATION,										
	ERR_LINK,
	STARTUP_OK,
	TEST,
	ERR_TRANS_ZERO,
	ERR_TRANS_OVERFLOW,
	ERR_READ_CARD_ID_EMPTY,
	ERR_TRANS_RESULT_UNKNOWN
};

TftActualScreen tftActualScreen 
	= TftActualScreen::CONNECTING_NETWORK;				// Открытый сейчас экран

// Параметры вызова функции tftPrintLines
struct TftPrintLinesOptions {
	int16_t 	top			= 0;						// Верхняя граница области, по которой центрируется группа строк (0 если надо на весь экран)
    int16_t 	bottom		= 0;						// Нижняя граница области, по которой центрируется группа строк (если 0 то будет tft.height т.е. весь экран)
    uint16_t 	interval	= 10;						// Расстояние между строчками
};

#pragma endregion

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ТЕХНИЧЕСКИЕ ФУНКЦИИ //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma region techFoo

// Очищает экран и заливает его выбранным цветом (по умолчанию цвет стороны восток/запад)
void tftClearScreen(uint16_t colorBack = tftColorBack, uint16_t colorText = tftColorText) {
	tft.setTextColor(colorText);
	tft.fillScreen(colorBack);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Меняет шрифт и заново вычисляет типографскую высоту нового (в том числе по символам кирилицы!)
void tftSetFont(const GFXfont *font) {
	tft.setFont(font);
	// Настроить высоту шрифта и смещение baseline
    if (font == &Marske20) {
		// Marske 20
		tftFontHeight = TftFontsParameters::MARSKE_20_HEIGHT;
		tftFontBase = TftFontsParameters::MARSKE_20_BASE;
	}
	else if (font == &Marske50) {
		// Marske 50
		tftFontHeight = TftFontsParameters::MARSKE_50_HEIGHT;
		tftFontBase = TftFontsParameters::MARSKE_50_BASE;
	}
	else {
		// Другой шрифт TODO
		;
	}
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Обрезает выводимый текст если он шире maxWidth (в пикселях) и добавляет в конце "..." в случае обрезки
// Если maxWidth не задан, считает максимальной шириной ширину дисплея
template <typename AnyType>
String tftTrimLine(const AnyType& value, uint16_t maxWidth = tft.width()) {

	String _text = String(value);									// Преобразовать переменную в строку

    // Проверить, помещается ли строка
    int16_t _x1, _y1;
    uint16_t _w, _h;
    tft.getTextBounds(_text, 0, 0, &_x1, &_y1, &_w, &_h);

    if (_w <= maxWidth) {
		// Строка помещается - вернуть как есть
        return _text;
    }

	// Многоточие и его ширина
    const String _ellipsis = "...";
    tft.getTextBounds(_ellipsis, 0, 0, &_x1, &_y1, &_w, &_h);	    // Определить ширину многоточия
    if (_w > maxWidth) {
		// Задана такая максимальная ширина что даже многоточие не поместится
        return "";
    }

    String _result;
    // Определить момент до какого символа текст помещается
    for (size_t _i = 0; _i < _text.length();) {
		// Вычислить длину текущего символа в байтах т.к. length возвращает число байт, а кирилица занимает по 2 байта на символ
        uint8_t _c = _text[_i];
        size_t _charLength;
        if ((_c & 0x80) == 0) {
            _charLength = 1;				// ASCII 1 байт на символ
        }
        else if ((_c & 0xE0) == 0xC0) {
            _charLength = 2;				// UTF-8 2 байта на символ
        }
        else if ((_c & 0xF0) == 0xE0) {
            _charLength = 3;				// UTF-8 3 байта на символ
        }
        else if ((_c & 0xF8) == 0xF0) {
            _charLength = 4;				// UTF-8 4 байта на символ
        }
        else {
            break;
        }

        String _nextChar = _text.substring(_i, _i + _charLength);	// Извлечь текущий символ с учетом его длины
        String _test = _result + _nextChar + _ellipsis;				// Добавить очередной символ и многоточие к формируемой строке
        tft.getTextBounds(_test, 0, 0,&_x1, &_y1,&_w, &_h);			// Вычислить длину строки после добавления к ней очередного символа
        if (_w > maxWidth) {
            break;													// Следующий символ вместе с ... уже не помещается
        }

        _result += _nextChar;										// С очередным символом все еще помещается, добавить его к строке
        _i += _charLength;
    }

    return _result + _ellipsis;										// Вернуть обрезанную строку с многоточием
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Выводит указанный текст/переменную по координатам (y это координата СРЕДНЕЙ ЛИНИИ строки текста)
template <typename AnyType>
void tftPrint(const AnyType& value, uint16_t x, uint16_t y) {
    tft.setCursor(x, y);
    tft.print(tftTrimLine(value));							// Вывести текст проверив влезает ли он в экран, если нет обрезать
}

// Выводит указанный текст/переменную в центре по оси X, на высоте y (y это координата СРЕДНЕЙ ЛИНИИ строки текста)
template <typename AnyType>
void tftPrint(const AnyType& value, int16_t y) {
	String _text = String(value);
	_text = tftTrimLine(_text);								// Проверить влезает ли текст в экран если нет обрезать
    int16_t _x1, _y1;
    uint16_t _w, _h;
    tft.getTextBounds(_text, 0, y, &_x1, &_y1, &_w, &_h);
    int16_t _x = (tft.width() - _w) / 2 - _x1;
    tft.setCursor(_x, y);
    tft.print(_text);
}

// Выводит указанный текст/переменную в центре по осям X и Y
template <typename AnyType>
void tftPrint(const AnyType& value) {
	String _text = String(value);
	_text = tftTrimLine(_text);								// Проверить влезает ли текст в экран если нет обрезать
    int16_t _x1, _y1;
    uint16_t _w, _h;
    tft.getTextBounds(_text, 0, 0, &_x1, &_y1, &_w, &_h);
    int16_t _x = (tft.width() - _w) / 2 - _x1;
    int16_t _y = (tft.height() - _h) / 2 - _y1;
    tft.setCursor(_x, _y);
    tft.print(_text);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Выводит несколько строк текста, каждая строка по центру по X, весь блок в середине области между options.top и options.botton (по умолчанию весь экран), с интервалом между строками options.interval
// Примеры вызовов: 
// tftPrintLines(TftPrintLinesOptions{}, "В лесу", "родилась", "елочка"); 			- во весь экран, интервал между строк стандартный
// tftPrintLines(TftPrintLinesOptions{0,20}, "В лесу", "родилась"); 				- в середине области от 0 до 20, интервал между строк стандартный
// tftPrintLines(TftPrintLinesOptions{10,0,5}, "В лесу");							- в середине области от 10 до конца экрана, интервал между строк 5 пикселей
template <typename... Args>
void tftPrintLines(const TftPrintLinesOptions& options, const Args&... lines) {
	static_assert(sizeof...(lines) > 0, 
		"tftPrintLines требует минимум одну строку");								// Защита от вызова без единой строки аргументов: компилятор выдаст ошибку при попытке так вызвать
    String _lines[] = {String(lines)...};											// Переместить массив аргументов в массив строк
    constexpr size_t N = sizeof...(lines);											// N = количество переданных строк для вывода
	int16_t _bottom = (options.bottom == 0) ? tft.height() : options.bottom;		// Нижняя граница блока: tft.height если задан 0, иначе заданный параметр
    uint16_t _lineStep = tftFontHeight + options.interval;							// Шаг между base line соседних строк
    uint16_t _totalHeight = tftFontHeight * N + options.interval * (N - 1);			// Общая высота блока
    int16_t _blockTop = options.top + ((_bottom - options.top) - _totalHeight) / 2;	// Верх блока
    for (size_t _i = 0; _i < N; _i++) {
		_lines[_i] = tftTrimLine(_lines[_i]);										// Проверить влезает ли текст в экран если нет обрезать
		int16_t _x1, _y1;
    	uint16_t _w, _h;
        tft.getTextBounds(_lines[_i], 0, 0, &_x1, &_y1, &_w, &_h);					// Определить ширину текущей строки
        int16_t _x = (tft.width() - _w) / 2 - _x1;									// Центрировать строку по X
        int16_t _lineTop = _blockTop + _i * _lineStep;								// Положение верхней границы строки
        int16_t _y = _lineTop - tftFontBase;										// Координата base по верхней границе
        tft.setCursor(_x, _y);
        tft.print(_lines[_i]);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Форматирует число добавляя пробелы каждые три знака для удобного восприятия
// Если указаны единицы измерения unit, добавляет в конце пробел и единицы измерения, иначе ничего не добавляет
String tftFormatNumber(int32_t balance, const String& unit = "") {
    String _result = String(balance);
    // Если в начале знак минус, добавить пробел после него и пропустить при подсчете символов
	uint8_t _start = 0;							// Позиция первой цифры
	if (_result[0] == '-') {
		// Баланс отрицательный
		_result = "- " + _result.substring(1);	// Добавить пробел после знака минуса
		_start = 2;								// Цифры начинаются с позиции 2
	}
    // Добавить пробелы справа налево каждые 3 цифры
    for (int _i = _result.length() - 3; _i > _start; _i -= 3) {
        _result = _result.substring(0, _i) + " " + _result.substring(_i);
    }
    // Добавить единицу измерения, если она указана
    if (unit != "") {
        _result += " ";
        _result += unit;
    }
    return _result;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Инициализация дисплея
void tftInit(bool vostokMode) {
    // Цвета оформления восток/запад
	if (vostokMode) {
		tftColorBack = TFT_COLOR_BACK_VOSTOK;
		tftColorText = TFT_COLOR_TEXT_VOSTOK;
		tftBalanceUnit = TFT_BALANCE_UNIT_LOSA;
	}
	else {
		tftColorBack = TFT_COLOR_BACK_ZAPAD;
		tftColorText = TFT_COLOR_TEXT_ZAPAD;
		tftBalanceUnit = TFT_BALANCE_UNIT_MONEY;
	}
	tft.initR(INITR_BLACKTAB);							// Инициализация
	tft.setRotation(TFT_ROTATION);						// Положение дисплея
	tftSetFont(&Marske20);								// Установка шрифта
	//tft.setTextSize(1);								// Масштаб шрифта (допустимые значения 1, 2, 3)
    tft.setTextColor(tftColorText);						// Цвет шрифта
	// tft.setTextColor(ST77XX_WHITE, ST77XX_BLUE); 	// Второй аргумент красит фон непосредственно в районе самого текста
	tft.setTextWrap(false);								// Отключить перенос не влезающего текста на новую строку. Важно: если true getTextBounds будет тоже выдавать ширину с учетом переноса! 
	tftPrint("TFT INIT OK");
}

#pragma endregion

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ФУКЦИИ ЭКРАНОВ МЕНЮ //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma region screenFoo

// Изменение динамических параметров экранов, вызывать каждый цикл
// Принимает текущее время для отображения на экране MAIN в формате Unix Timestamp. timeUnix=0 - время неизвестно
// Принимает текущую вводимую сумму перевода для отображения на экране TRANS_AMOUNT
void tftProcessing(uint32_t timeUnix, uint32_t transferAmount) {

	static bool  screenMainOpenTrg = false;						// Определить момента открытия главного экрана
	static bool  screenTransAmountOpenTrg = false;				// Определить момента открытия экрана ввода суммы перевода

	if (tftActualScreen == TftActualScreen::MAIN || tftActualScreen == TftActualScreen::TRANS_AMOUNT) {
		// Открыт один из экранов где требуется динамическое изменение графики

		// Таймер мигания
		static bool blinkOn = true;								// Сейчас мигающий символ должен быть включен
		static TonTimer blinkTimer;
		bool _blinkTrg = blinkTimer.Q();						// Момент смены состояния blickOn (активно 1 цикл)
		if (_blinkTrg) {
			blinkOn = !blinkOn;
		}
		blinkTimer.Parameters(!_blinkTrg,TFT_BLINK_TIME,TimeFormat::Miliseconds);

		if (tftActualScreen == TftActualScreen::MAIN) {
			// Главный экран - отобюражение текущего времени и мигание двоеточия
			
			static int16_t colonX = 0;							// Координата двоеточия X - рассчитывается при полной перерисовки времени
			static uint16_t colonWidth = 0;						// Ширина двоеточия - рассчитывается при полной перерисовки времени
			const int16_t _Y = 56;								// Координата строки времени Y

			// Полная перерисовка времени когда минуты изменились или экран был только что открыт
			static uint8_t prevMinutes = 255;
			uint8_t _currentMinutes = (timeUnix / 60) % 60;		// Текущие минуты текущего часа
			if (_currentMinutes != prevMinutes || !screenMainOpenTrg) {

				// Перерисовать строку времени только когда минуты изменились или это первое выполнение tftProcessing после открытия главного экрана

				tftSetFont(&Marske50);							// Шрифт для времени
				uint8_t _currentHours = (timeUnix / 3600) % 24;	// Текущие часы

				char _hoursText[3] = "??";						// Время в формате текста
    			char _minutesText[3] = "??";

				// Проверка валидно ли время. Если время не было синхронизировано, отображать "??:??"
				if (timeUnix != 0) {
					// Время валидно
					// Преобразовать время в текст в формате "1 -> 01" добавив ноль перед одной цифрой
					snprintf(_hoursText, sizeof(_hoursText), "%02u", _currentHours);
					snprintf(_minutesText, sizeof(_minutesText), "%02u", _currentMinutes);
				}

				// Определить размеры полной строки "ЧЧ:ММ"
				String _timeText = String(_hoursText) + ":" + String(_minutesText);
				int16_t _x1, _y1;
				uint16_t _w, _h;
				tft.getTextBounds(_timeText, 0, 0, &_x1, &_y1, &_w, &_h);

				// Координата для вывода посередине полной строки "ЧЧ:ММ"
				int16_t _x = (tft.width() - _w) / 2 - _x1;

				// Очистить область вывода времени
				tft.fillRect(0, _Y + tftFontBase, tft.width(), tftFontHeight, tftColorBack);

				// Вывести часы
				tft.setCursor(_x, _Y);
    			tft.print(_hoursText);

				// Получить координату начала двоеточия
				colonX = tft.getCursorX();

				// Вывести двоеточие
				tft.print(":");

				// Вычислить ширину двоеточия
				colonWidth = tft.getCursorX() - colonX;

				// Вывести минуты
				tft.print(_minutesText);

				// Если двоеточие должно быть выключено, очистить его область
				if (!blinkOn) {
					tft.fillRect(colonX, _Y + tftFontBase, colonWidth, tftFontHeight, tftColorBack);
				}

				tftSetFont(&Marske20);							// Вернуть обычный шрифт

			}
			prevMinutes = _currentMinutes;
			screenMainOpenTrg = true;

			// Перерисовка только области двоеточия когда его нужно показать или отобразить
			if (_blinkTrg) {
				tftSetFont(&Marske50);								// Шрифт для времени
				if (blinkOn) {
					// Отобразить двоеточие
					tft.setCursor(colonX, _Y);						// Вывести двоеточие по рассчитанным координатам двоеточия
    				tft.print(":");
				}
				else {
					// Убрать двоеточие
					tft.fillRect(colonX, _Y + tftFontBase, colonWidth, tftFontHeight, tftColorBack);
				}
				tftSetFont(&Marske20);								// Вернуть обычный шрифт
			}

		}
		else {

			// Экран ввода суммы перевода - отображение текущей суммы и мигание нижним подчеркиванием

			static uint32_t prevTransferAmount = 0;
			if (transferAmount != prevTransferAmount || _blinkTrg || !screenTransAmountOpenTrg) {

				// Перерисовать строку суммы только когда сумма поменялась или должен появится/исчезнуть мигающий символ '_', либо при первом входе на экран

				// Отформатировать вводимую сумму для удобства отображения
				String _amount = tftFormatNumber(transferAmount);
				if (transferAmount == 0) {
					// Пока ничего не введено - не отображать ноль (опционально)
					_amount = "";
				}

				String _amountWithCursor = _amount + "_";

				// Вычислить размеры строки суммы включая '_'
				int16_t _x1, _y1;
				uint16_t _w, _h;
				tft.getTextBounds(_amountWithCursor, 0, 0, &_x1, &_y1, &_w, &_h);

				// Задать координаты вывода: по X отцентрировать так как будто '_" всегда есть, по Y задать вручную
				int16_t _x = (tft.width() - _w) / 2 - _x1;
				const int16_t _Y = 70;
				tft.setCursor(_x, _Y);

				// Очистить область вывода суммы (полностью по ширине, а по высоте плюс минус _GAP пикселей от шрифта)
				const uint8_t _GAP = 5;
				tft.fillRect(
					0, 
					_Y + tftFontBase - _GAP,  
					tft.width(), 
					tftFontHeight + _GAP * 2, 
					tftColorBack
				);

				// Вывести строку по координатам отцентрированным с учетом наличия '_' но сам '_' показывать только если нужно
				if (blinkOn) {
					// Показывать вместе с '_'
					tft.print(_amountWithCursor);
				}
				else {
					// Показывать без '_'
					tft.print(_amount);
				}

			}
			prevTransferAmount = transferAmount;
			screenTransAmountOpenTrg = true;

		}

	}

	if (tftActualScreen != TftActualScreen::MAIN) {
		// Открыт любой другой экран кроме главного
		screenMainOpenTrg = false;
	}

	if (tftActualScreen != TftActualScreen::TRANS_AMOUNT) {
		// Открыт любой другой экран кроме ввода суммы перевода
		screenTransAmountOpenTrg = false;
	}

}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ConnectingNetwork& screen) {
	tftActualScreen = TftActualScreen::CONNECTING_NETWORK;
	tftClearScreen();
	tftPrintLines(TftPrintLinesOptions{},
		"ПОДКЛЮЧЕНИЕ",
		"К СЕТИ..."
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ConnectingMySQL& screen) {
	tftActualScreen = TftActualScreen::CONNECTING_MYSQL;
	tftClearScreen();
	tftPrintLines(TftPrintLinesOptions{},
		"ПОДКЛЮЧЕНИЕ",
		"К БД..."
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::Main& screen) {
	tftActualScreen = TftActualScreen::MAIN;
	tftClearScreen();
	// Отображением времени на дисплее вместе с мигающим двоеточием занимается tftProcessing()
	tftPrintLines(TftPrintLinesOptions{70,tft.height(),3},
		"ПРИЛОЖИТЕ",
		"КАРТУ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ReadOk& screen) {
	tftActualScreen = TftActualScreen::READ_OK;
	tftClearScreen();
	tftPrintLines(TftPrintLinesOptions{},
		"КАРТА",
		"ПРОЧИТАНА",
		"*        БАЛАНС",
		"#  ПЕРЕВЕСТИ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrReadCard& screen) {
	tftActualScreen = TftActualScreen::ERR_READ_CARD;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"ОШИБКА",
		"ЧТЕНИЯ",
		"КАРТЫ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrUserNotFound& screen) {
	tftActualScreen = TftActualScreen::ERR_USER_NOT_FOUND;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"ОШИБКА",
		"ПОЛЬЗО-",
		"ВАТЕЛЬ",
		"НЕ НАЙДЕН"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::Balance& screen) {
	tftActualScreen = TftActualScreen::BALANCE;
	tftClearScreen();

	// Разбить имя по пробелам на 3 строки
	String _name[3] = {"","",""};									// Массив из трех строчек слов имени
	int16_t _space1 = screen.name.indexOf(' ');						// Найти индекс первого пробела
	if (_space1 == -1) {
		// Нет пробелов - одно слово
		_name[0] = screen.name;
	}
	else {
		// Более одного слова
		_name[0] = screen.name.substring(0, _space1);				// Сохранить первое слово до пробела не включая пробел
		int16_t _space2 = screen.name.indexOf(' ', _space1 + 1);	// Найти индекс второго пробела
		if (_space2 == -1) {
			// Нет второго пробела - два слова
			_name[1] = screen.name.substring(_space1 + 1);			// Сохранить второе слово от первого символа после первого пробела и до конца строки
		}
		else {
			// Есть второй пробел - три или более слов
			_name[1] = screen.name.substring(_space1 + 1, _space2);	// Сохранить второе слово от первого символа после первого пробела и до второго пробела (не включительно)
        	_name[2] = screen.name.substring(_space2 + 1);			// Сохранить весь оставшийся текст в третье слово от первого символа после второго пробела и до конца строки
		}
	}

	// Составление строки баланса
	String _balance;
	if (screen.balance <= -1000000000) {
		// Баланс отрицательный и слишком большой - не поместится на экран при выводе
		_balance = "< -1 МЛРД.";
	}
	else {
		// Баланс помещается на экран
		_balance = tftFormatNumber(screen.balance);
	}

	// Вывести на дисплея имя
	const int16_t _TOP = 0;
	const int16_t _BOTTOM = 85;
	const uint8_t _INTERVAL = 3;
	if (_name[2] != "") {
		// Имя из трех строк
		tftPrintLines(TftPrintLinesOptions{_TOP,_BOTTOM,_INTERVAL},
			_name[0],
			_name[1],
			_name[2]
		);
	}
	else if (_name[1] != "") {
		// Имя из двух строк
		tftPrintLines(TftPrintLinesOptions{_TOP,_BOTTOM,_INTERVAL},
			_name[0],
			_name[1]
		);
	}
	else if  (_name[0] != "") {
		// Имя из одной строки
		tftPrintLines(TftPrintLinesOptions{_TOP,_BOTTOM,_INTERVAL},
			_name[0]
		);
	}
	else {
		// Пустое имя
		tftPrintLines(TftPrintLinesOptions{_TOP,_BOTTOM,_INTERVAL},
			"< NO NAME >"
		);
	}

	// Вывести на дисплей баланс и единицы измерения баланса
	tftPrint(_balance,100);
	tftPrint(tftBalanceUnit,122);

}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::TransAmount& screen) {
	tftActualScreen = TftActualScreen::TRANS_AMOUNT;
	tftClearScreen();

	// Отображением суммы на дисплее вместе с мигающим нижним подчеркиванием занимается tftProcessing()

	// Вывод заголовка "Сумма:"
	const int16_t _TOP = 0;
	const int16_t _BOTTOM = 52;
	const uint8_t _INTERVAL = 3;
	if (tftBalanceUnit == TFT_BALANCE_UNIT_MONEY) {
		// Запад - предупреждение о кратности 100
		tftPrintLines(TftPrintLinesOptions{_TOP,_BOTTOM,_INTERVAL},
			"СУММА " + String(tftBalanceUnit) + ":",
			"(КРАТНО 100)"
		);
	}
	else {
		// Восток - нет предупреждения о кратности 100
		tftPrintLines(TftPrintLinesOptions{_TOP,_BOTTOM,_INTERVAL},
			"СУММА " + String(tftBalanceUnit) + ":"
		);
	}

	// Вывод информации по управлению
	tftPrint("*      УДАЛИТЬ",100);
	tftPrint("#  ПЕРЕВЕСТИ",122);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrTransAmountIncorrect& screen) {
	tftActualScreen = TftActualScreen::ERR_TRANS_AMOUNT_INCORRECT;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"ОШИБКА",
		"НЕ ВЕРНАЯ",
		"СУММА",
		"ПОВТОРИТЕ"
	);

}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::TransReceiverCard& screen) {
	tftActualScreen = TftActualScreen::TRANS_RECEIVER_CARD;
	tftClearScreen();
	tftPrintLines(TftPrintLinesOptions{},
		"ПРИЛОЖИТЕ",
		"КАРТУ",
		"ПОЛУЧАТЕЛЯ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::TransSuccess& screen) {
	tftActualScreen = TftActualScreen::TRANS_SUCCESS;
	tftClearScreen();
	tftPrintLines(TftPrintLinesOptions{},
		"ПЕРЕВОД",
		"ВЫПОЛНЕН"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrOperation& screen) {
	tftActualScreen = TftActualScreen::ERR_OPERATION;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	if (screen.errCode == "") {
		// Код ошибки не указан
		tftPrintLines(TftPrintLinesOptions{},
			"ОШИБКА",
			"ЗАПРОСА",
			"К БД"
		);
	}
	else {
		// Код ошибки указан
		tftPrintLines(TftPrintLinesOptions{},
			"ОШИБКА",
			"ЗАПРОСА",
			"ERR CODE:",
			screen.errCode
		);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrLink& screen) {
	tftActualScreen = TftActualScreen::ERR_LINK;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"НЕТ СВЯЗИ",
		"C БД",
		"СООБЩИ",
		"МАСТЕРУ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::StartupOk& screen) {
	tftActualScreen = TftActualScreen::STARTUP_OK;
	tftClearScreen();
	tftPrintLines(TftPrintLinesOptions{},
		"ЗАПУСК",
		"ЗАВЕРШЕН"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::Test& screen) {
	tftActualScreen = TftActualScreen::TEST;
	tftClearScreen();
	// tftPrint("АБВГДЕЖЗ",23);
	// tftPrint("ИЙКЛМНОП",46);
	// tftPrint("РСТУФХЦЧ",69);
	// tftPrint("ШЩЬЫЪЭЮЯ",92);
	// tftPrint("абвгдежз",23);
	// tftPrint("ийклмноп",46);
	// tftPrint("рстуфхцч",69);
	// tftPrint("шщъыьэюя",92);
	// tftPrint("12345678",23);
	// tftPrint("90ABCDEF",46);
	// tftPrint("GHIJKLMN",69);
	// tftPrint("OPQRSTUV",92);
	// tftPrint("WXYZ#!()",115);
	tftPrintLines(TftPrintLinesOptions{0,tft.height(),1},
		"АБВГДЕЖЗ",
		"ИЙКЛМНОП",
		"РСТУФХЦЧ",
		"ШЩЬЫЪЭЮЯ",
		"1234567890",
		"!@#$%^&*()_"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrTransZero& screen) {
	tftActualScreen = TftActualScreen::ERR_TRANS_ZERO;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"НЕДОС-",
		"ТАТОЧНО",
		"СРЕДСТВ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrTransOverflow& screen) {
	tftActualScreen = TftActualScreen::ERR_TRANS_OVERFLOW;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"ПРЕВЫШЕН",
		"ПРЕДЕЛ",
		"СУММЫ У",
		"ПОЛУЧАТЕЛЯ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrReadCardIdEmpty& screen) {
	tftActualScreen = TftActualScreen::ERR_READ_CARD_ID_EMPTY;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"CARD ID",
		"НЕ ЗАПИСАН",
		"СООБЩИ",
		"МАСТЕРУ"
	);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// Переход на экран, принимает тип экрана и необходимые аргументы для наличии
// Пример вызова: tftSetScreen(TftScreen::Balance{name,balance}); или tftSetScreen(TftScreen::Connecting{});
void tftSetScreen(const TftScreen::ErrTransResultUnknown& screen) {
	tftActualScreen = TftActualScreen::ERR_TRANS_RESULT_UNKNOWN;
	tftClearScreen(TFT_COLOR_BACK_ERROR,TFT_COLOR_TEXT_ERROR);
	tftPrintLines(TftPrintLinesOptions{},
		"ОШИБ. СВЯЗИ",
		"ПЕРЕВОД МОГ",
		"ПРОИЗОЙТИ",
		"ПРОВЕРЬТЕ",
		"БАЛАНСЫ"
	);
}

#pragma endregion

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
#endif // CyberpunkTFT_h
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////