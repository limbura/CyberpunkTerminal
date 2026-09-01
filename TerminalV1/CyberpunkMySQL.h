// Методы для устройств, осуществляющие работу с БД MySQL

#ifndef CyberpunkMySQL_h
#define CyberpunkMySQL_h

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// БИБЛИОТЕКИ //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

#include <ESP32_MySQL_Eres/src/ESP32_MySQL.h>			// MySQL - локальный форк т.к. в библиотеки делал правки
#include <TerminalSettings.h>                           // Настройки MySQL терминала

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ОБЪЯВЛЕНИЯ //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

ESP32_MySQL_Connection mysqlConn((Client *)&client);	// Объект для работы с MySQL

// Коды ошибок, возвращаемых методами
enum class MySQLError : uint8_t {
    NO_ERROR				= 0,	// Метод выполнен успешно
    SENDER_NOT_FOUND		= 1,	// Пользователя (или отправителя платежа) с указанным cardId нет в БД
	RECEIVER_NOT_FOUND		= 2,	// Пользователя получателя платежа с указанным cardId нет в БД
	ZERO_DENY				= 3,	// Недостаточно средств. Исполнение приведет к снижению баланса ниже нуля - операция не выполнена
	RECEIVER_OVERFLOW		= 4,	// Переполнение INT32 в БД. Исполнение приведет к выход значения за пределы переменной - операция не выполнена
    NOT_CONNECTED			= 5,	// Ошибка при подключении к БД
    QUERY_ERROR				= 6,    // Ошибка при выполнении запроса к БД (БД вернула Error в ответ на запрос, подробнее в логах при высоком уровне дебага MySQL библиотеки)
    INCORRECT_DATA			= 7		// Формат полученных от БД данных отличается от ожидаемого
};

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ФУКЦИИ //
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Выводит в Serial код ошибки MySQLError
void mysqlPrintErrCode(MySQLError errCode) {
    switch (errCode)
    {
    case MySQLError::NO_ERROR:
        ESP32_MYSQL_DISPLAY("MySQLError: NO_ERROR: Нет ошибок, успешное выполнение.");
        break;
    case MySQLError::SENDER_NOT_FOUND:
        ESP32_MYSQL_DISPLAY("MySQLError: SENDER_NOT_FOUND: Пользователя (или отправителя платежа) с указанным cardId нет в БД.");
        break;
    case MySQLError::RECEIVER_NOT_FOUND:
        ESP32_MYSQL_DISPLAY("MySQLError: RECEIVER_NOT_FOUND: Пользователя получателя платежа с указанным cardId нет в БД.");
        break;
    case MySQLError::ZERO_DENY:
        ESP32_MYSQL_DISPLAY("MySQLError: ZERO_DENY: Недостаточно средств. Исполнение приведет к снижению баланса ниже нуля - операция не выполнена.");
        break;
    case MySQLError::RECEIVER_OVERFLOW:
        ESP32_MYSQL_DISPLAY("MySQLError: RECEIVER_OVERFLOW: Переполнение INT32 в БД. Исполнение приведет к выход значения за пределы переменной - операция не выполнена.");
        break;
    case MySQLError::NOT_CONNECTED:
        ESP32_MYSQL_DISPLAY("MySQLError: NOT_CONNECTED: Ошибка при подключении к БД.");
        break;
    case MySQLError::QUERY_ERROR:
        ESP32_MYSQL_DISPLAY("MySQLError: QUERY_ERROR: Ошибка при выполнении запроса к БД (БД вернула Error в ответ на запрос, подробнее в логах при высоком уровне дебага MySQL библиотеки).");
        break;
    case MySQLError::INCORRECT_DATA:
        ESP32_MYSQL_DISPLAY("MySQLError: INCORRECT_DATA: Формат полученных от БД данных отличается от ожидаемого.");
        break;
    default:
        ESP32_MYSQL_DISPLAY("MySQLError: Неизвестный код ошибки.");;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Есть ли сейчас соединение с БД
bool mysqlIsConnected() {
    return mysqlConn.connected();
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Открыть и поддерживать соединение с БД. Вызывать каждый цикл. isNetworkConnect - WiFi / Ethernet подключен
void mysqlProcessing(bool isNetworkConnect) {
    static bool mySQlConnFailReported = false;			// Информация о неудаче при подключении была выведена в Serial
	if (isNetworkConnect) {
		// WiFi подключен
		if (!mysqlConn.connected()) {
			// Соединение с БД не установлено
			// Установить соединение
			if (mysqlConn.connectNonBlocking(MYSQL_SERVER_IP, MYSQL_SERVER_PORT, MYSQL_USER, MYSQL_PASSW) != RESULT_FAIL) {
				// Соединение установлено
				PRINTL("mysqlProcessing: cоединение с БД установлено.");
			}
			else {
				// Не удалось установить соединение
				if (!mySQlConnFailReported) {
					// Сообщение о неудаче еще не было показано в Serial
					PRINTL("mysqlProcessing: не удалось установить соединение с БД, новая попытка каждый цикл...");
					mySQlConnFailReported = true;
				}
				mysqlConn.close();						// Закрыть соединение чтобы попытаться снова
			}
		}
		else {
			// Соединение с БД уже установлено
			mySQlConnFailReported = false;
		}
	}
	else {
		// WiFi / Ethernet не подключен
		mysqlConn.close();								// Закрыть соединение
		mySQlConnFailReported = false;
	}
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Служебная функция фактически повторяющая clear_ok_packet из библиотеки, потому что в библиотеке она private
// Нужна чтобы очистить OK_PACKET который MySQL присылает после выполнения процедур через CALL чтобы недочитанный пакет не оставался в буфере и не ломал последующие запросы
bool mysqlClearProcedureResult(ESP32_MySQL_Connection& mysqlConn) {
    int _num;
    do {
        _num = mysqlConn.client->available();
        if (_num > 0) {
            if (!mysqlConn.read_packet() ||
                mysqlConn.packet_len <= 0 ||
                mysqlConn.packet_len > MAX_TRANSMISSION_UNIT) {
                return false;
            }
            if (mysqlConn.get_packet_type() != ESP32_MYSQL_OK_PACKET) {
                mysqlConn.parse_error_packet();
                return false;
            }
        }
    } while (_num > 0);
    return true;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Получает текущее время сервера MySQL в формате unix timestamp и записывает его в time
MySQLError mysqlGetTime(uint32_t& time) {

    ESP32_MySQL_Query _mysqlQueryMem(&mysqlConn);    	        // Создать экземпляр query
    MySQLError _errCode = MySQLError::NO_ERROR;                 // Инициализация возвращаемого кода ошибки функции
    time = 0;                                                   // Инициализация возвращаемого значения

    // Составить строку запроса
	String _request = String("SELECT UNIX_TIMESTAMP();");

	// Вывод запроса в Serial
	ESP32_MYSQL_DISPLAY1("mysqlGetTime: отправка запроса: ",_request);

    // Выполнить запрос
	if (_mysqlQueryMem.execute(_request.c_str())) {
        // Успешное выполнение запроса
        // Прочитать в ответе колонки и строки
        column_names *_cols = _mysqlQueryMem.get_columns();
        row_values *_row = _mysqlQueryMem.get_next_row();
        if ((_row != NULL) && (_cols != NULL) ) {
            // Данные есть
            char* _strTime = _row->values[0];
            // Проверка допустимости значения
            if (_strTime == nullptr || _strTime[0] == '\0') {
                // Значение пустое
                ESP32_MYSQL_DISPLAY("mysqlGetTime: БД вернула пустое значение.");
                _errCode = MySQLError::INCORRECT_DATA;
            }
            else {
                // Значение не пустое
                char* _endPtr;
                unsigned long _time = strtoul(_strTime, &_endPtr, 10);    // Конвертация в unsigned long, в endPtr попадает место где остановился
                if (*_endPtr != '\0') {
                    // Значение не является числом
                    ESP32_MYSQL_DISPLAY1("mysqlGetTime: БД вернула значение, не являющееся числом: ",_strTime);
                    _errCode = MySQLError::INCORRECT_DATA;
                }
                else {
                    // Значение является числом
                    time = (uint32_t)_time;
                    ESP32_MYSQL_DISPLAY1("mysqlGetTime: чтение успешно: ",time);
                    _errCode = MySQLError::NO_ERROR;
                }
            }
        }
        else {
            // Данных нет
            ESP32_MYSQL_DISPLAY("mysqlGetTime: в ответе нет значения.");
            _errCode = MySQLError::INCORRECT_DATA;
        }
        // Дочитать результат SELECT до конца чтобы данные не остались в буфере и не вышли в начале следующего запроса
        uint32_t _dataCounter = 0;
        while (_mysqlQueryMem.get_next_row() != NULL) {
            // Вызывать get_next_row пока она не вернет NULL 
            _dataCounter++;
            if (_dataCounter > 1) {
                ESP32_MYSQL_DISPLAY("mysqlGetTime: в ответ на запрос пришло слишком много данных.");
            }
        }
	}
    else {
        // Ошибка при выполнении запроса
		ESP32_MYSQL_DISPLAY("mysqlGetTime: ошибка выполнения запроса SELECT (ошибка _mysqlQueryMem.execute), код ош. см. debug сообщения ESP32_MySQL.");
		_errCode = MySQLError::QUERY_ERROR;
    }

    return _errCode;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Читает баланс пользователя и его имя по указанному cardId и возвращает в balance и name
// Если sourceLosa = true, читает losa, иначе money
MySQLError mysqlReadBalanceAndName(uint64_t cardId, bool sourceLosa, int32_t& balance, String& name) {

    ESP32_MySQL_Query _mysqlQueryMem(&mysqlConn);    	        // Создать экземпляр query
    MySQLError _errCode = MySQLError::NO_ERROR;                 // Инициализация возвращаемого кода ошибки функции
    balance = 0;                                                // Инициализация возвращаемого значения
    name = "";                                                  // Инициализация возвращаемого значения

    // Определить читать деньги или соц рейтинг
    const char* _colBalance;
    if (sourceLosa)
        _colBalance = MYSQL_DB_CONFIG.COL_LOSA;
    else
        _colBalance = MYSQL_DB_CONFIG.COL_MONEY;

    // Составить строку запроса
	String _request = String("SELECT ") + _colBalance + ", " + MYSQL_DB_CONFIG.COL_NAME + 
                + " FROM " + MYSQL_DB_CONFIG.DB_NAME + "." + MYSQL_DB_CONFIG.TABLE_BALANCE 
                + " WHERE " + MYSQL_DB_CONFIG.COL_CARD_ID + " = '" + cardId + "';";

	// Вывод запроса в Serial
	ESP32_MYSQL_DISPLAY1("mysqlReadBalanceAndName: отправка запроса: ",_request);

    // Выполнить запрос
	if (_mysqlQueryMem.execute(_request.c_str())) {
        // Успешное выполнение запроса
        // Прочитать в ответе колонки и строки
        column_names *_cols = _mysqlQueryMem.get_columns();
        row_values *_row = _mysqlQueryMem.get_next_row();
        if (_cols!= NULL) {
            if (_row != NULL) {
                // Колонки в ответе есть, строки есть - данные есть
                char* _strBalance = _row->values[0];		// Первая колонка - баланс
                char* _strName = _row->values[1];			// Вторая колонка - имя
                // Проверка значения баланса
                if (_strBalance == nullptr || _strBalance[0] == '\0') {
                    // Значение баланса пустое
                    ESP32_MYSQL_DISPLAY("mysqlReadBalanceAndName: БД вернула пустое значение баланса.");
                    _errCode = MySQLError::NO_ERROR;
                }
                else {
                    // Значение баланса не пустое
                    char* _endPtr;
                    int64_t _int64value = strtol(_strBalance, &_endPtr, 10);    // Конвертация в long, в endPtr попадает место где остановился
                    if (*_endPtr != '\0') {
                        // Значение баланса не является числом
                        ESP32_MYSQL_DISPLAY1("mysqlReadBalanceAndName: БД вернула значение баланса, не являющееся числом: ",_strBalance);
                        _errCode = MySQLError::NO_ERROR;
                    }
                    else {
                        // Значение баланса является числом, проверка что оно влезает в int32
                        if (_int64value < INT32_MIN || _int64value > INT32_MAX) {
                            // Значение вне диапазона
                            ESP32_MYSQL_DISPLAY1("mysqlReadBalanceAndName: БД вернула баланс вне диапазона int32: ",_strBalance);
                            _errCode = MySQLError::NO_ERROR;
                        }
                        else {
                            // Значение баланса в диапазоне
                            balance = (int32_t)_int64value;
                            // Проверка значения имени
                            if (_strName == nullptr) {
                                // Значение имени пустое
                                ESP32_MYSQL_DISPLAY("mysqlReadBalanceAndName: БД вернула NULL вместо имени.");
                                _errCode = MySQLError::NO_ERROR;
                            }
                            else {
                                // Значение имени не пустое
                                if (_strName[0] == '\0') {
                                    // Имя не заполнено (пустая строка)
                                    ESP32_MYSQL_DISPLAY("mysqlReadBalanceAndName: поле имени не заполнено.");
                                    _errCode = MySQLError::NO_ERROR;
                                }
                                else {
                                    name = String(_strName);
                                }
                                // Все проверки завершены, чтение успешно
                                ESP32_MYSQL_DISPLAY3("mysqlReadBalanceAndName: чтение успешно: ", name, " , ", balance);
                                _errCode = MySQLError::NO_ERROR;
                            }
                        }
                    }
                }
                // Дочитать результат SELECT до конца чтобы данные не остались в буфере и не вышли в начале следующего запроса
                uint32_t _dataCounter = 0;
                while (_mysqlQueryMem.get_next_row() != NULL) {
                    // Вызывать get_next_row пока она не вернет NULL 
                    _dataCounter++;
                    if (_dataCounter > 2) {
                        ESP32_MYSQL_DISPLAY("mysqlReadBalanceAndName: в ответ на запрос пришло слишком много данных, проверь код процедуры, БД, уникальность card_id!");
                    }
                }
            }
            else {
                // Строк нет
                ESP32_MYSQL_DISPLAY("mysqlReadBalanceAndName: в ответе нет значения / SELECT не нашел ни одной строки.");
                _errCode = MySQLError::SENDER_NOT_FOUND;
            }
        }
        else {
            // Колонок нет
            ESP32_MYSQL_DISPLAY("mysqlReadBalanceAndName: в ответе нет колонок.");
            _errCode = MySQLError::INCORRECT_DATA;
        }
	}
    else {
        // Ошибка при выполнении запроса
		ESP32_MYSQL_DISPLAY("mysqlReadBalanceAndName: ошибка выполнения запроса SELECT (ошибка _mysqlQueryMem.execute), код ош. см. debug сообщения ESP32_MySQL.");
		_errCode = MySQLError::QUERY_ERROR;
    }

    return _errCode;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Переводит amount баланса от пользователя с sorceCardId пользователю с receiverCardId
// Если sourceLosa = true, влияет на losa, иначе на money. Amount должно быть положительным. Если в результате баланс отправителя должен стать отрицательным, не выполняет перевод
MySQLError mysqlTransferBalance(uint64_t senderCardId, uint64_t receiverCardId, uint32_t amount, bool sourceLosa) {

    ESP32_MySQL_Query _mysqlQueryMem(&mysqlConn);    	        // Создать экземпляр query
    MySQLError _errCode = MySQLError::NO_ERROR;                 // Инициализация возвращаемого кода ошибки функции

    // Составить запрос
    String _request = String("CALL ") + MYSQL_DB_CONFIG.DB_NAME + ".transferBalanceTerminal(" + senderCardId + ", " + receiverCardId + ", " + amount + ", " + sourceLosa + ");";

    // Вывод запроса в Serial
	ESP32_MYSQL_DISPLAY1("mysqlTransferBalance: отправка запроса: ",_request);

    // Выполнить запрос
    if ( _mysqlQueryMem.execute(_request.c_str()) ) {
        // Успешное выполнение запроса
        // Проверить возвращаемый хранимой процедурой code
        column_names *_cols = _mysqlQueryMem.get_columns();
        row_values *_row = _mysqlQueryMem.get_next_row();
        if (_row != NULL && _cols != NULL) {
            // Данные есть
            char* _strErrCodeFromMySql = _row->values[0];
            // Проверка допустимости значения
            if (_strErrCodeFromMySql == nullptr || _strErrCodeFromMySql[0] == '\0') {
                // Значение пустое
                ESP32_MYSQL_DISPLAY("mysqlTransferBalance: процедура выполнена успешно, но вернула пустое значение.");
                _errCode = MySQLError::NO_ERROR;
            }
            else {
                // Значение не пустое
                char* _endPtr;
                uint8_t _errCodeFromMySql = strtol(_strErrCodeFromMySql, &_endPtr, 10);    // Конвертация в uint8, в endPtr попадает место где остановился
                if (*_endPtr != '\0') {
                    // Значение не является числом
                    ESP32_MYSQL_DISPLAY1("mysqlTransferBalance: процедура выполнена успешно, но вернула не цифровое значение. ",_strErrCodeFromMySql);
                    _errCode = MySQLError::NO_ERROR;
                }
                else {
                    // Значение является числом
                    PRINTL("mysqlTransferBalance: процедура выполнена успешно.");
                    _errCode = (MySQLError)_errCodeFromMySql;
                }
            }
        }
        else {
            // Данных нет
            ESP32_MYSQL_DISPLAY("mysqlTransferBalance: процедура выполнена успешно, но ничего не вернула.");
            _errCode = MySQLError::NO_ERROR;
        }
        // Дочитать полученные данные до конца чтобы данные не остались в буфере и не вышли в начале следующего запроса
        uint32_t _dataCounter = 0;
        while (_mysqlQueryMem.get_next_row() != NULL) {
            // Вызывать get_next_row пока она не вернет NULL 
            _dataCounter++;
            if (_dataCounter > 1) {
                ESP32_MYSQL_DISPLAY("mysqlReadBalance: в ответ на запрос пришло слишком много данных, проверь код процедуры, БД, уникальность card_id!");
            }
        }
        // Очистить служебные OK-пакеты после CALL
		_mysqlQueryMem.clear_ok_packet();
    }
    else {
        // Ошибка при выполнении запроса
        ESP32_MYSQL_DISPLAY("mysqlTransferBalance: ошибка выполнения процедуры (ошибка _mysqlQueryMem.execute), код ош. см. debug сообщения ESP32_MySQL.");
        _errCode = MySQLError::QUERY_ERROR;
    }

    return _errCode;

}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

/* Изменеие баланса - не используется

// Увеличивает или уменьшает баланс пользователю с указанным cardId на величину amount
// Если amount отрицательное - уменьшает. Если sourceLosa = true, влияет на losa, иначе на money. Если уменьшение баланса сделает его отрицательным, оно не будет выполнено.
MySQLError changeBalance(uint64_t cardId, int32_t amount, bool sourceLosa, ESP32_MySQL_Connection& mysqlConn, const MySQLDbConfig& MYSQL_DB_CONFIG) {

    // Попытка прочитать баланс пользователя
    int32_t _balance = 0;
    MySQLError _readErr = mysqlReadBalance(cardId,sourceLosa,_balance,mysqlConn,MYSQL_DB_CONFIG);

    // Обработка ошибок при чтении баланса
    if (_readErr != MySQLError::NO_ERROR) {
        // Есть ошибка
        return _readErr;
    }
    else {
        // Успешное чтение баланса, проверить не является ли запись попыткой уменьшить баланс ниже нуля
        if ((_balance + amount) < 0) {
            // При записи баланс станет меньше нуля
            ESP32_MYSQL_DISPLAY("changeBalance: недостаточно средств, запись не выполнена.");
            return MySQLError::ZERO_DENY;
        }
        else {
            // При записи баланс не станет меньше нуля
            ESP32_MySQL_Query _mysqlQueryMem(&mysqlConn);    	// Создать экземпляр query
            if (mysqlConn.connected()) {
                // Определить читать деньги или соц рейтинг
                const char* _colBalance;
                if (sourceLosa)
                    _colBalance = MYSQL_DB_CONFIG.COL_LOSA;
                else
                    _colBalance = MYSQL_DB_CONFIG.COL_MONEY;
                // Определить прибавлять или вычитать
                // Составить запрос
                String _request = String("UPDATE ") + MYSQL_DB_CONFIG.DB_NAME + "." + MYSQL_DB_CONFIG.TABLE_BALANCE + " SET " +
                            _colBalance + " = " + _colBalance + " + " + amount + " WHERE " + MYSQL_DB_CONFIG.COL_CARD_ID + " = " + cardId + ";";
                ESP32_MYSQL_DISPLAY(_request);
                // Выполнить запрос
                if ( !_mysqlQueryMem.execute(_request.c_str()) ) {
                    ESP32_MYSQL_DISPLAY("changeBalance: ошибка записи.");
                    return MySQLError::QUERY_ERROR;
                }
                else {
                    ESP32_MYSQL_DISPLAY("changeBalance: запись успешна.");
                    return MySQLError::NO_ERROR;
                }
            }
            else {
                ESP32_MYSQL_DISPLAY("changeBalance: ошибка при подключении к БД.");
                return MySQLError::NOT_CONNECTED;
            }
        }
    }
}

*/

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
#endif // CyberpunkMySQL_h
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////