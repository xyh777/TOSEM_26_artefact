#!/usr/bin/env python3
# -*- coding: utf-8 -*-


from bs4 import BeautifulSoup
import re

final_entries = {}

def process_message(raw_msg):
	processed_msg = "" 

##      Control Messages

	ident="[\']?[a-zA-Z_][a-zA-Z0-9-#_]*[\']?"
	rel_op="[<>=!]=?"
	number="[0-9]+"
	ident_mod="[a-zA-Z_][a-zA-Z0-9-#_]*"

	ident_pat = re.compile(ident_mod)
	ident_patx = re.compile(ident)
	rel_op_pat = re.compile(rel_op)
	number_pat = re.compile(number)

	p1 = re.compile("Loop condition is true. [\s]*Entering loop body")
	p2 = re.compile("Loop condition is false. [\s]*Execution continues on line [0-9]+")
	p3 = re.compile("Execution continues on line [0-9]*")
	p4 = re.compile("\'\\?\' condition is false")
	p5 = re.compile("\'\\?\' condition is true")
	p6 = re.compile("Taking false branch")
	p7 = re.compile("Taking true branch")
	p8 = re.compile("Control jumps to \'case [0-9]+:\' [\s]*at line [0-9]+")
	p9 = re.compile("Control jumps to \'case " + ident + ":\' [\s]*at line [0-9]+")
	p10 = re.compile("Control jumps to the \'default\' case [\s]*at line [0-9]+")
	p11 = re.compile("Control jumps to line [0-9]+")
	p12 = re.compile("Within the expansion of the macro " + ident + ":")
	p13 = re.compile("Loop condition is false. [\s]*Exiting loop")

	if p1.match(raw_msg):
		processed_msg = 'Loop condition is true'
	elif p2.match(raw_msg):
		processed_msg = 'Loop condition is false'
	elif p13.match(raw_msg):
		processed_msg = 'Loop condition is false'
	elif p3.match(raw_msg):
		processed_msg = 'Loop condition is false'
	elif p4.match(raw_msg):
		processed_msg = '? condition is false'
	elif p5.match(raw_msg):
		processed_msg = '? condition is true'
	elif p6.match(raw_msg):
		processed_msg = 'Taking false branch'
	elif p7.match(raw_msg):
		processed_msg = 'Taking true branch'
	elif p8.match(raw_msg): ## Control jumps to 'case [0-9]+:' at line [0-9]+
		case_num = re.findall("[0-9]+", raw_msg)
		processed_msg = "Case " + str(case_num[0])
	elif p9.match(raw_msg): ## Control jumps to 'case 'var':' at line [0-9]+
		case_var = re.findall(ident_pat, raw_msg)
		processed_msg = "Case " + str(case_var[4])
	elif p10.match(raw_msg): 
		processed_msg = 'Case default'
	elif p11.match(raw_msg):
		processed_msg = ''
	elif p12.match(raw_msg):
		processed_msg = ''
	else:
		processed_msg = ''

##      Event Messages

	e1 = re.compile("Assuming " +  ident + " is [0-9]+")
	e2 = re.compile("Assuming " + ident + " is equal to [0-9]+")
	e3 = re.compile("Assuming " + ident + " is not equal to [0-9]+")
	e4 = re.compile("Assuming " + ident + " is null")
	e5 = re.compile("Assuming " + ident + " is non-null")
	e6 = re.compile("Assuming " + ident + " is not equal to null")
	e7 = re.compile("Assuming " + ident + " is not equal to non-null")
	e8 = re.compile("Assuming " + ident + " is not equal to " + ident)
	e9 = re.compile("Assuming " + ident + " is " + rel_op + " " + ident)
	e10 = re.compile("Assuming " + ident + " is " + rel_op + " [0-9]+")
	e11 = re.compile("Assuming " + ident + " is equal to null")
	e12 = re.compile("Assuming " + ident + " is not null")
	e13 = re.compile("Assuming " + ident + " is not non-null")
	e14 = re.compile("Assuming " + ident + " is equal to " + ident)
	e15 = re.compile(ident + " initialized to [0-9]+")
	e16 = re.compile(ident + " initialized here")
	e17 = re.compile(ident + " initialized to a null pointer value")
	e18 = re.compile("Function call argument is an uninitialized value")
	e19 = re.compile(ident + " declared without an initial value")
	e20 = re.compile("Null pointer value stored to " + ident)
	e21 = re.compile("Null pointer value stored to field " + ident)
	e22 = re.compile("Null pointer value stored to " + ident + "\\." + ident)
	e23 = re.compile("The value [0-9]+ is assigned to " + ident)
	e24 = re.compile(" is a garbage value")
	e25 = re.compile("Returning zero \\(loaded from " + ident + "\\)")
	e26 = re.compile("Memory is allocated")
	e27 = re.compile("Calling " + ident)
	e28 = re.compile("Returning from " + ident)
	e29 = re.compile("Value assigned to " + ident)

	e30 = re.compile("Potential leak of memory pointed to by " + ident)
	e31 = re.compile("Null pointer passed as an argument to a " + ident + " parameter")
	e32 = re.compile("Access to field " + ident + " results in a dereference of a null pointer \\(loaded from variable " + ident + "\\)")
	e33 = re.compile("Dereference of null pointer \\(loaded from variable " + ident + "\\)")
	e34 = re.compile("Division by zero")
	e35 = re.compile("Array access \\(from variable " + ident + "\\) results in a null pointer dereference")
	e36 = re.compile("Assuming " + ident + " is false")
	e37 = re.compile("Assuming field " + ident + " is false")
	e38 = re.compile("Assuming " + ident + " is true")
	e39 = re.compile("Assuming field " + ident + " is true")
	
	p_special = re.compile("Dereference of null pointer (loaded from variable 'xtmp')")
	p_special_x = re.compile("'xtmp' initialized to a null pointer value")

	e40 = re.compile("Null pointer passed to 1st parameter expecting 'nonnull'");
	e41 = re.compile("Use of memory after it is freed");

	if p_special.match(raw_msg): ## Dereference of null pointer (loaded from variable 'xtmp')
		processed_msg = 'xtmp'
	elif p_special_x.match(raw_msg): ## 'xtmp' initialized to a null pointer value
		processed_msg = ''
	elif e1.match(raw_msg): ## Assuming 'var' is [0-9]+
		var_name = re.findall(ident_pat, raw_msg)
		val = re.findall(number_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == " + str(val[0])
	elif e2.match(raw_msg): ## Assuming 'var' is equal to [0-9]+
		var_name = re.findall(ident_pat, raw_msg)
		val = re.findall(number_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == " + str(val[0])
	elif e3.match(raw_msg): ## Assuming 'var' is not equal to [0-9]+
		var_name = re.findall(ident_pat, raw_msg)
		val = re.findall(number_pat, raw_msg)
		processed_msg = str(var_name[1]) + " != " + str(val[0])
	elif e4.match(raw_msg): ## Assuming 'var' is null 
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == NULL"
	elif e5.match(raw_msg): ## Assuming 'var' is non-null 
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " != NULL"
	elif e6.match(raw_msg): ## Assuming 'var' is not equal to null
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " != NULL"
	elif e7.match(raw_msg): ## Assuming 'var' is not equal to non-null
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == NULL"
	elif e8.match(raw_msg): ## Assuming 'var1' is not equal to 'var2'
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " != " + str(var_name[6])
	elif e9.match(raw_msg): ## Assuming 'var1' is 'rel_op' 'var2'
		var_name = re.findall(ident_pat, raw_msg)
		optr = re.findall(rel_op_pat, raw_msg) 
		processed_msg = str(var_name[1]) + " " + str(optr[0]) + " " + str(var_name[3])
	elif e10.match(raw_msg): ## Assuming 'var' is 'rel_op' [0-9]+
		var_name = re.findall(ident_pat, raw_msg)
		optr = re.findall(rel_op_pat, raw_msg) 
		val = re.findall(number_pat, raw_msg)
		processed_msg = str(var_name[1]) + " " + str(optr[0]) + " " + str(val[0])
	elif e11.match(raw_msg): ## Assuming 'var' is equal to null
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == NULL"
	elif e12.match(raw_msg): ## Assuming 'var' is not null
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " != NULL"
	elif e13.match(raw_msg): ## Assuming 'var' is not non-null
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == NULL"
	elif e14.match(raw_msg): ## Assuming 'var1' is equal to 'var2'
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == " + str(var_name[5])
	elif e15.match(raw_msg): ## 'var' initialized to [0-9]+
		var_name = re.findall(ident_pat, raw_msg)
		val = re.findall(number_pat, raw_msg)
		processed_msg = str(var_name[0]) + " == " + str(val[0])
	elif e16.match(raw_msg): 
		processed_msg = ''
	elif e17.match(raw_msg): ## 'var' initialized to a null pointer value 
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[0]) + " == NULL"
	elif e18.match(raw_msg): 
		processed_msg = ''
	elif e19.match(raw_msg): 
		processed_msg = ''
	elif e20.match(raw_msg): 
		processed_msg = ''
	elif e21.match(raw_msg): 
		processed_msg = ''
	elif e22.match(raw_msg): 
		processed_msg = ''
	elif e23.match(raw_msg): ## The value [0-9]+ is assigned to 'var'
		var_name = re.findall(ident_pat, raw_msg)
		val = re.findall(number_pat, raw_msg)
		processed_msg = str(var_name[5]) + " == " + str(val[0])
	elif e24.match(raw_msg): 
		processed_msg = ''
	elif e25.match(raw_msg): ## Returning zero (loaded from 'var')
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[4]) + " == 0"
	elif e26.match(raw_msg): 
		processed_msg = ''
	elif e27.match(raw_msg): 
		processed_msg = ''
	elif e28.match(raw_msg): 
		processed_msg = ''
	elif e29.match(raw_msg): 
		processed_msg = ''
	elif e30.match(raw_msg): ## Potential leak of memory pointed to by " + ident
		processed_msg = 'xtmp' 
	elif e31.match(raw_msg): ## Null pointer passed as an argument to a " + ident + " parameter"
		processed_msg = '' 
	elif e32.match(raw_msg): ## Access to field " + ident + " results in a dereference of a null pointer (loaded from variable " + ident + ")"
		processed_msg = 'xtmp'  
	elif e33.match(raw_msg): ## Dereference of null pointer (loaded from variable " + ident + ")"
		processed_msg = 'xtmp' 
	elif e34.match(raw_msg): ## Division by zero
		processed_msg = 'xtmp' 
	elif e35.match(raw_msg): ## Array access (from variable " + ident + ") results in a null pointer dereference
		processed_msg = 'xtmp' 
	elif e36.match(raw_msg): ## Assuming 'var' is false
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == false"
	elif e37.match(raw_msg): ## Assuming field 'var' is false
		processed_msg = ''
	elif e38.match(raw_msg): ## Assuming 'var' is true
		var_name = re.findall(ident_pat, raw_msg)
		processed_msg = str(var_name[1]) + " == true"
	elif e39.match(raw_msg): ## Assuming field 'var' is true
		processed_msg = ''
	if e40.match(raw_msg): ## Null pointer passed to 1st parameter expecting 'nonnull' 
		processed_msg = 'xtmp'
	if e41.match(raw_msg): ## Use of memory after it is freed
		processed_msg = 'xtmp'

	return processed_msg

def parse_file(soup):
	table = soup.find('table', {'class': 'code'})
	line_no = 0
	e_dict = {}
	empty_list = []
	for tr in table.find_all('tr'):
		text = None
		path_idx = None
		msg_type = None
		prev_tr = None
		if tr.has_attr('data-linenumber'):
			line_no = tr['data-linenumber']
		else:
			# path idx
			div = tr.find('div', {'class': 'PathIndex'})
			
			try:
				path_idx = int(div.text) # 13.1 ...
			except ValueError:
				continue
			# msg type
			div = tr.find('div', {'class': 'msg'})
			
			if div:
				if 'msgControl' in div['class']:
					msg_type = 1
				if 'msgEvent' in div['class']:
					msg_type = 0
			# msg text
			table = tr.find('table')
			if table:
				tds = table.find_all('td', {'class': None})
				tds = [td for td in tds if not td.has_attr('valign') and not td.find('div')]
				text = tds[0].text
			# output
			if text:
				text = process_message(text)
				if text == "":
					empty_list.append(path_idx-1)
				entry = str(line_no) + ": " + str(path_idx - 1) + ": " + str(msg_type) + ": " + str(text) 
				e_dict[path_idx - 1] = entry
	adjust_entries(e_dict, empty_list)
	print_entries()

def adjust_entries(e_dict, empty_list):
	length = len(e_dict)
	y = 0

	for x in sorted(e_dict.keys()):
		if (x not in empty_list):
			entry_list = e_dict[x].split(": ")
			final_entries[y] = entry_list[0] + ": " + str(y) + ": " + entry_list[2] + ": " + entry_list[3] 
			y = y + 1

def print_entries():
	length = len(final_entries)

	for x in range(length):
		print(final_entries[x])

def main(args):
	if len(args) != 2:
		print('usage:', args[0], '<report.html>')
		return 1

	with open(args[1]) as f:
		soup = BeautifulSoup(f, 'html.parser')
		parse_file(soup)

	return 0


if __name__ == '__main__':
	import sys
	sys.exit(main(sys.argv))
