//
//  Macro.cpp
//  OpenKey
//
//  Created by Tuyen on 8/4/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//

#include "Macro.h"
#include "Vietnamese.h"
#include "Engine.h"
#include <iostream>
#include <memory.h>
#include <fstream>

using namespace std;

//main data
map<vector<Uint32>, MacroData> macroMap;

extern int vCodeTable;
//local variable
static int c = 0;
static bool _macroFlag = false;
static Uint16 _kChar = 0;
static Uint32 _charBuff;
static int _kMacro;

static void convert(const string& str, vector<Uint32>& outData) {
    outData.clear();
    wstring data = utf8ToWideString(str);
    Uint32 t = 0;
    int kSign = -1;
    int k = 0;
    for (int i = 0; i < data.size(); i++) {
        t = (Uint32)data[i];
        
        //find normal character fist
        if (_characterMap.find(t) != _characterMap.end()) {
            outData.push_back(_characterMap[t]);
            continue;
        }
        
        //find character which has tone/mark
        for (map<Uint32, vector<Uint16>>::iterator it = _codeTable[0].begin(); it != _codeTable[0].end(); ++it) {
            kSign = -1;
            k = 0;
            for (int j = 0; j < it->second.size(); j++) {
                if ((Uint16)t == it->second[j]) {
                    kSign = 0;
                    outData.push_back(_codeTable[vCodeTable][it->first][k] | CHAR_CODE_MASK);
                    break;
                }//end if
                k++;
            }
            if (kSign != -1)
                break;
        }
        if (kSign != -1)
            continue;
        
        //find other character
        outData.push_back(t | PURE_CHARACTER_MASK); //mark it as pure character
    }
}

/**
 * data structure:
 * byte 0 and 1: macro count
 *
 * byte n: macroText size (macroTextSize)
 * byte n + macroTextSize: macroText data
 *
 * byte m, m+1: macroContentSize
 * byte m+1 + macroContentSize: macroContent data
 *
 * ...
 * next macro
 */
void initMacroMap(const Byte* pData, const int& size) {
    macroMap.clear();
    if (pData == NULL || size < 2) return;
    Uint16 macroCount = 0;
    Uint32 cursor = 0;
    memcpy(&macroCount, pData + cursor, 2);
    cursor += 2;
    Uint8 macroTextSize;
    Uint16 macroContentSize;
    for (int i = 0; i < macroCount; i++) {
        if (cursor >= (Uint32)size) break;
        macroTextSize = pData[cursor++];
        if (cursor + macroTextSize + 2 > (Uint32)size) break;
        string macroText((const char*)pData + cursor, macroTextSize);
        cursor += macroTextSize;
        
        memcpy(&macroContentSize, pData + cursor, 2);
        cursor += 2;
        if (cursor + macroContentSize > (Uint32)size) break;
        string macroContent((const char*)pData + cursor, macroContentSize);
        cursor += macroContentSize;
        
        MacroData data;
        data.macroText = macroText;
        data.macroContent = macroContent;
        
        vector<Uint32> key;
        convert(macroText, key);
        convert(macroContent, data.macroContentCode);
        
        macroMap[key] = data;
    }
}

void getMacroSaveData(vector<Byte>& outData) {
    outData.clear();
    Uint16 totalMacro = (Uint16)macroMap.size();
    outData.push_back((Byte)totalMacro);
    outData.push_back((Byte)(totalMacro>>8));
    
    for (std::map<vector<Uint32>, MacroData>::iterator it = macroMap.begin(); it != macroMap.end(); ++it) {
        size_t textSize = it->second.macroText.size();
        if (textSize > 255) textSize = 255;
        outData.push_back((Byte)textSize);
        for (size_t j = 0; j < textSize; j++) {
            outData.push_back((Byte)it->second.macroText[j]);
        }
        
        size_t contentSize = it->second.macroContent.size();
        if (contentSize > 65535) contentSize = 65535;
        Uint16 macroContentSize = (Uint16)contentSize;
        outData.push_back((Byte)macroContentSize);
        outData.push_back((Byte)(macroContentSize>>8));
        for (size_t j = 0; j < macroContentSize; j++) {
            outData.push_back((Byte)it->second.macroContent[j]);
        }
    }
}

static bool modifyCaseUnicode(Uint32& code, const bool& isUpperCase=true) {
    _charBuff = code;
    if (code & PURE_CHARACTER_MASK) {
        return false;
    }
    if (!(code & CHAR_CODE_MASK)) { //for normal char
        if (isUpperCase) {
            code |= CAPS_MASK;
        } else {
            code &= ~CAPS_MASK;
        }
        return code != _charBuff;
    }
    
    //for unicode character
    if (vCodeTable < 0 || vCodeTable >= 5) {
        return false;
    }
    for (map<Uint32, vector<Uint16>>::iterator it = _codeTable[vCodeTable].begin(); it != _codeTable[vCodeTable].end(); ++it) {
        for (_kMacro = 0; _kMacro < (int)it->second.size(); _kMacro++) {
            if ((Uint16)code == it->second[_kMacro]) {
                if (_kMacro % 2 == 0 && !isUpperCase && _kMacro + 1 < (int)it->second.size())
                    _kMacro++;
                else if (_kMacro % 2 != 0 && isUpperCase && _kMacro - 1 >= 0)
                    _kMacro--;
                code = _codeTable[vCodeTable][it->first][_kMacro] | CHAR_CODE_MASK;
                return code != _charBuff;
            }//end if
        }
    }
    return false;
}

bool findMacro(vector<Uint32>& key, vector<Uint32>& macroContentCode) {
    for (c = 0; c < (int)key.size(); c++) {
        key[c] = getCharacterCode(key[c]);
    }
    if (macroMap.find(key) != macroMap.end()) {
        macroContentCode.clear();
        MacroData data = macroMap[key];
        macroContentCode = data.macroContentCode;
        return true;
    }
    if (vAutoCapsMacro && !key.empty()) {
        _macroFlag = false;
        for (c = 1; c < (int)key.size(); c++) {
            if (modifyCaseUnicode(key[c], false)) {
                _macroFlag = true;
            }
        }
        
        if (modifyCaseUnicode(key[0], false)) {
            if (macroMap.find(key) != macroMap.end()) {
                macroContentCode.clear();
                MacroData data = macroMap[key];
                macroContentCode = data.macroContentCode;
                for (c = 0; c < (int)macroContentCode.size(); c++) {
                    if (c == 0 || _macroFlag) {
                        if (macroContentCode[c] & PURE_CHARACTER_MASK) {
                            continue;
                        }
                        _kChar = keyCodeToCharacter(macroContentCode[c]);
                        if (_kChar != 0) {
                            _kChar = (Uint16)toupper(_kChar);
                            if (_characterMap.find(_kChar) != _characterMap.end()) {
                                macroContentCode[c] = _characterMap[_kChar];
                            }
                            continue;
                        }
                        if (macroContentCode[c] & CHAR_CODE_MASK) {
                            modifyCaseUnicode(macroContentCode[c], true);
                        }
                    }
                }
                return true;
            }
        }
    }
    return false;
}

bool hasMacro(const string& macroName) {
    vector<Uint32> key;
    convert(macroName, key);
    return (macroMap.find(key) != macroMap.end());
}

void getAllMacro(vector<vector<Uint32>>& keys, vector<string>& macroTexts, vector<string>& macroContents) {
    keys.clear();
    macroTexts.clear();
    macroContents.clear();
    for (std::map<vector<Uint32>, MacroData>::iterator it = macroMap.begin(); it != macroMap.end(); ++it) {
        keys.push_back(it->first);
        macroTexts.push_back(it->second.macroText);
        macroContents.push_back(it->second.macroContent);
    }
}

bool addMacro(const string& macroText, const string& macroContent) {
    vector<Uint32> key;
    convert(macroText, key);
    if (macroMap.find(key) == macroMap.end()) { //add new macro
        MacroData data;
        data.macroText = macroText;
        data.macroContent = macroContent;
        convert(macroContent, data.macroContentCode);
        macroMap[key] = data;
    } else { //edit this macro
        macroMap[key].macroContent = macroContent;
        convert(macroContent, macroMap[key].macroContentCode);
    }
    return true;
}

bool deleteMacro(const string& macroText) {
    vector<Uint32> key;
    convert(macroText, key);
    if (macroMap.find(key) != macroMap.end()) {
        macroMap.erase(key);
        return true;
    }
    return false;
}

void onTableCodeChange() {
    map<vector<Uint32>, MacroData> updatedMap;
    for (std::map<vector<Uint32>, MacroData>::iterator it = macroMap.begin(); it != macroMap.end(); ++it) {
        vector<Uint32> newKey;
        convert(it->second.macroText, newKey);
        MacroData updatedData = it->second;
        convert(updatedData.macroContent, updatedData.macroContentCode);
        updatedMap[newKey] = updatedData;
    }
    macroMap.swap(updatedMap);
}

void saveToFile(const string& path) {
    ofstream myfile;
    myfile.open(path.c_str());
    if (!myfile.is_open()) {
        return;
    }
    myfile << ";Compatible OpenKey Macro Data file for UniKey*** version=1 ***\n";
    for (std::map<vector<Uint32>, MacroData>::iterator it = macroMap.begin(); it != macroMap.end(); ++it) {
        myfile <<it->second.macroText << ":" << it->second.macroContent<<"\n";
    }
    myfile.close();
}

void readFromFile(const string& path, const bool& append) {
    ifstream myfile(path.c_str());
    string line;
    int k = 0;
    size_t pos = 0;
    string name, content;
    if (myfile.is_open()) {
        if (!append) {
            macroMap.clear();
        }
        while (getline (myfile,line) ) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            k++;
            if (k == 1 && !line.empty() && line[0] == ';') continue;
            pos = line.find(":");
            if (string::npos != pos) {
                name = line.substr(0, pos);
                content = line.substr(pos + 1, line.length() - pos - 1);
                while (name.compare("") == 0 && content.compare("") != 0) {
                    pos = content.find(":");
                    if (string::npos != pos) {
                        name += ":";
                        name += content.substr(0, pos);
                        content = content.substr(pos + 1, content.length() - pos - 1);
                    } else {
                        break;
                    }
                }

                if (name.compare("") != 0 && !hasMacro(name)) {
                    addMacro(name, content);
                }
            }
        }
        myfile.close();
    }
}
