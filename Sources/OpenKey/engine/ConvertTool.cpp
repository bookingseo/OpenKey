//
//  ConvertTool.cpp
//  OpenKey
//
//  Created by Tuyen on 9/4/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//
#include <algorithm>
#include <cwctype>
#include "ConvertTool.h"
#include "Engine.h"
#include <iostream>
#include <memory.h>

//option
bool convertToolDontAlertWhenCompleted = false;
bool convertToolToAllCaps = false;
bool convertToolToAllNonCaps = false;
bool convertToolToCapsFirstLetter = false;
bool convertToolToCapsEachWord = false;
bool convertToolRemoveMark = false;
Uint8 convertToolFromCode = 0;
Uint8 convertToolToCode = 0;
int convertToolHotKey = 0;

static vector<Uint8> _breakCode = {'.', '?', '!'};

static bool findKeyCode(const Uint32& charCode, const Uint8& code, int& j, int& k) {
    if (code >= 5) {
        return false;
    }
    //find character which has tone/mark
    for (map<Uint32, vector<Uint16>>::iterator it = _codeTable[code].begin(); it != _codeTable[code].end(); ++it) {
        for (size_t z = 0; z < it->second.size(); z++) {
            if (charCode == it->second[z] && charCode != 0) {
                j = (int)it->first;
                // In TCVN3, marked vowels share the same code for upper/lower slots and represent lowercase.
                if (z % 2 == 0 && z + 1 < it->second.size() && it->second[z] == it->second[z + 1]) {
                    k = (int)(z + 1);
                } else {
                    k = (int)z;
                }
                return true;
            }//end if
        }
    }
    return false;
}

static Uint16 getUnicodeCompoundMarkIndex(const Uint16& mark) {
    for (int i = 0; i < 5; i++) {
        if (mark == _unicodeCompoundMark[i]) {
            return ((i + 1) << 13);
        }
    }
    return 0;
}

static void appendConvertedChar(vector<wchar_t>& out, int j, int k, bool shouldUpperCase) {
    bool isCaseTransform = convertToolToAllCaps || convertToolToAllNonCaps ||
                           convertToolToCapsFirstLetter || convertToolToCapsEachWord;
    bool isUpper = (k % 2 == 0);
    if (convertToolToAllCaps || shouldUpperCase) {
        isUpper = true;
    } else if (convertToolToAllNonCaps || (isCaseTransform && !shouldUpperCase)) {
        isUpper = false;
    }

    if (convertToolRemoveMark) {
        Uint16 baseChar = keyCodeToCharacter((Uint8)j);
        baseChar = isUpper ? (Uint16)towupper(baseChar) : (Uint16)towlower(baseChar);
        out.push_back((wchar_t)baseChar);
        return;
    }

    int targetK = k;
    if (isUpper && k % 2 != 0) {
        targetK = k - 1;
    } else if (!isUpper && k % 2 == 0) {
        targetK = k + 1;
    }
    Uint16 target = _codeTable[convertToolToCode][j][targetK];

    if (convertToolToCode == 0 || convertToolToCode == 1) { //Unicode, TCVN3
        out.push_back((wchar_t)target);
    } else if (convertToolToCode == 2 || convertToolToCode == 4) { //VNI, VN Locale 1258
        if (HIBYTE(target) > 32) {
            out.push_back((wchar_t)(Uint8)target);
            out.push_back((wchar_t)(target >> 8));
        } else {
            out.push_back((wchar_t)(Uint8)target);
        }
    } else if (convertToolToCode == 3) { //Unicode Compound
        if ((target >> 13) > 0) {
            out.push_back((wchar_t)(target & 0x1FFF));
            out.push_back((wchar_t)_unicodeCompoundMark[(target >> 13) - 1]);
        } else {
            out.push_back((wchar_t)target);
        }
    }
}

string convertUtil(const string& sourceString) {
    if (convertToolFromCode >= 5 || convertToolToCode >= 5) {
        return sourceString;
    }
    wstring data = utf8ToWideString(sourceString);
    Uint16 t = 0, target = 0;
    int j = 0, k = 0, p = 0;
    vector<wchar_t> _temp;
    bool hasBreak = false;
    bool isCaseTransform = convertToolToAllCaps || convertToolToAllNonCaps ||
                           convertToolToCapsFirstLetter || convertToolToCapsEachWord;
    bool shouldUpperCase = false;
    if (convertToolToCapsFirstLetter || convertToolToCapsEachWord)
        shouldUpperCase = true;
    if (convertToolToAllNonCaps)
        shouldUpperCase = false;
    
    for (size_t i = 0; i < data.size(); i++) {
        p = 0;
        //find char with multi-code-unit tone/mark (VNI, CP1258, Unicode Compound)
        if (i + 1 < data.size()) {
            switch (convertToolFromCode) {
                case 2: //VNI
                case 4: //1258
                    t = (Uint16)data[i] | ((Uint16)data[i+1] << 8);
                    p = 1;
                    break;
                case 3:{ //Unicode Compound
                    target = getUnicodeCompoundMarkIndex((Uint16)data[i+1]);
                    if (target > 0){
                        t = (Uint16)data[i] | target;
                        p = 1;
                    } else {
                        t = (Uint16)data[i];
                    }
                    break;
                }
                default:
                    t = (Uint16)data[i];
                    break;
            }
            
            if (findKeyCode(t, convertToolFromCode, j, k)) {
                i += p;
                appendConvertedChar(_temp, j, k, shouldUpperCase);
                shouldUpperCase = false;
                hasBreak = false;
                continue;
            }
        }
        
        //find single code-unit character in source code table
        t = (Uint16)data[i];
        if (findKeyCode(t, convertToolFromCode, j, k)) {
            appendConvertedChar(_temp, j, k, shouldUpperCase);
            shouldUpperCase = false;
            hasBreak = false;
            continue;
        }
        
        //if dont find => normal char
        if (convertToolToAllCaps || shouldUpperCase)
            _temp.push_back((wchar_t)towupper(data[i]));
        else if (convertToolToAllNonCaps || (isCaseTransform && !shouldUpperCase))
            _temp.push_back((wchar_t)towlower(data[i]));
        else
            _temp.push_back(data[i]);
        
        if (t == '\n' || (hasBreak && t == ' ')) {
            if (convertToolToCapsFirstLetter || convertToolToCapsEachWord)
                shouldUpperCase = true;
        } else if (t == ' ' && convertToolToCapsEachWord) {
            shouldUpperCase = true;
        } else if (std::find(_breakCode.begin(), _breakCode.end(), t) != _breakCode.end()) {
            hasBreak = true;
        } else {
            shouldUpperCase = false;
            hasBreak = false;
        }
    }
    wstring str(_temp.begin(), _temp.end());
    return wideStringToUtf8(str);
}

