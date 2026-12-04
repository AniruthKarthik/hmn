grammar PAN;

program : (pan | INVALID)* EOF;

pan : PAN_NUMBER;

PAN_NUMBER : [A-Z][A-Z][A-Z][A-Z][A-Z][0-9][0-9][0-9][0-9][A-Z];

INVALID : ~[ \t\r\n]+;

WS : [ \t\r\n]+ -> skip;
