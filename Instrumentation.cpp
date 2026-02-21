#include "Instrumentation.hpp"

// Instrumentation Type: 1 -- Strict
// Instrumentation Type: 2 -- k-Strict
// Instrumentation Type: 3 -- Randomised 

// Instrumentation Type: 10 -- Nop Instrumentation for Strict
// Instrumentation Type: 20 -- Nop Instrumentation for k-Strict
// Instrumentation Type: 30 -- Nop Instrumentation for Randomised 

using namespace std;
using namespace clang;
using namespace clang::driver;
using namespace clang::tooling;
using namespace llvm;
using namespace clang::ast_matchers;

Rewriter rewriter;
SourceLocation MLoc;
int MCount = 0;
int GCount = 0;
int choice = 0;
int adjust = 0;

std::string klee_o_t_code = "klee_assume_sa(";
std::string klee_sa_o_t_code = "klee_assume_sa(";

std::string new_include_file = "inst.c";
std::string include_file = "inst.c";
map<int, set<Task> > taskMap;
int gLineNo;

std::map<std::string, std::string > name_type;

const Stmt* dStmt = NULL;

void printTask(Task t)
{
	std::cout << "Line Num: " << t.line_num << std::endl;
	std::cout << "Step Num: " << t.step_num << std::endl;
	std::cout << "Msg: " << t.msg << std::endl;
}

void printTaskMap()
{
	set<Task> tasks;

	for(map<int, set<Task> >::iterator it = taskMap.begin(); it != taskMap.end(); it++)
	{
		tasks = it->second;

		for(set<Task>::iterator sit = tasks.begin(); sit != tasks.end(); sit++)
		{
			printTask(*sit);
		}
	}
}

std::string getInstrumentationCode(int step_num, int count)
{
	std::string res;
	
	if(choice == 1 || choice == 10) // Strict
	{
		if(count == 0)
		{
			res = "\tif (STEP == " + std::to_string(step_num) + ")\n";
		}
		else
		{
			res = "\telse if (STEP == " + std::to_string(step_num) + ")\n";
		}
	}
	else if(choice == 2 || choice == 20) // k-Strict
	{
		if(count == 0)
		{
			res = "\tif (STEP == " + std::to_string(step_num) + ")\n";
		}
		else
		{
			res = "\telse if (STEP == " + std::to_string(step_num) + ")\n";
		}
	}
	else if(choice == 3 || choice == 30) // Randomised
	{
		if(count == 0)
		{
			res = "\tif (STEP == " + std::to_string(step_num) + ")\n\t{\n\t\tif(rand()%2 == 0)\n";
		}
		else
		{
			res = "\telse if (STEP == " + std::to_string(step_num) + ")\n\t{\n\t\tif(rand()%2 == 0)\n";
		}
	}
	else if(choice == 4) // No guards
	{
		res = "";
	}
	else if(choice == 5) // No guards
	{
		res = "";
	}

	return res;
}

// Helper Functions

bool getStmtString(const Stmt *S, std::string &Str, ASTContext *astContext)
{
	SourceManager *SrcManager;
	SrcManager = &rewriter.getSourceMgr();

	SourceRange StmtRange = S->getSourceRange();
	int RangeSize = rewriter.getRangeSize(StmtRange);

	SourceLocation Sloc, Eloc;

	Sloc = S->getBeginLoc();
	Eloc = S->getEndLoc();

	if (RangeSize == -1)
	{
		if (Sloc.isMacroID())
		{
			Sloc = SrcManager->getFileLoc(Sloc);
			Eloc = SrcManager->getFileLoc(StmtRange.getEnd());
			RangeSize = rewriter.getRangeSize(SourceRange(Sloc, Eloc));
		}
		else
		{
			SourceLocation ebloc, eeloc;

			ebloc = SrcManager->getExpansionLoc(Sloc);
			eeloc = SrcManager->getExpansionLoc(Eloc);

			RangeSize = rewriter.getRangeSize(SourceRange(ebloc, eeloc));

			if(RangeSize == -1)
			{
				return false;
			}
		}
	}

	const char *StartBuf = SrcManager->getCharacterData(Sloc);

	Str.assign(StartBuf, RangeSize);

	return true;
}

tok::TokenKind getTokenKind(SourceLocation Loc, const SourceManager &SM, const ASTContext *Context)
{
	Token Tok;
	SourceLocation Beginning = Lexer::GetBeginningOfToken(Loc, SM, Context->getLangOpts());

	const bool Invalid = Lexer::getRawToken(Beginning, Tok, SM, Context->getLangOpts());

//	assert(!Invalid && "Expected a valid token.");

	if (Invalid)
	{
		return tok::NUM_TOKENS;
	}

	return Tok.getKind();
}

SourceLocation forwardSkipWhitespaceAndComments(SourceLocation Loc, const SourceManager &SM, const ASTContext *Context)
{
//	assert(Loc.isValid());

	for (;;)
	{
		while (isWhitespace(*SM.getCharacterData(Loc)))
			Loc = Loc.getLocWithOffset(1);

		tok::TokenKind TokKind = getTokenKind(Loc, SM, Context);

		if (TokKind == tok::NUM_TOKENS || TokKind != tok::comment)
			return Loc;

//		Fast-forward current token.
		Loc = Lexer::getLocForEndOfToken(Loc, 0, SM, Context->getLangOpts());
	}
}

SourceLocation findEndLocation(SourceLocation LastTokenLoc, const SourceManager &SM, const ASTContext *Context)
{
	SourceLocation Loc = Lexer::GetBeginningOfToken(LastTokenLoc, SM, Context->getLangOpts());

	// Loc points to the beginning of the last (non-comment non-ws) token before end or ';'. assert(Loc.isValid());

	bool SkipEndWhitespaceAndComments = true;
	tok::TokenKind TokKind = getTokenKind(Loc, SM, Context);

	if (TokKind == tok::NUM_TOKENS || TokKind == tok::semi || TokKind == tok::r_brace)
	{
//		If we are at ";" or "}", we found the last token. We could use as well
//		`if (isa<NullStmt>(S))`, but it wouldn't work for nested statements.

		SkipEndWhitespaceAndComments = false;
	}

	Loc = Lexer::getLocForEndOfToken(Loc, 0, SM, Context->getLangOpts());

//	Loc points past the last token before end or after ';'.

	if (SkipEndWhitespaceAndComments)
	{
		Loc = forwardSkipWhitespaceAndComments(Loc, SM, Context);

		tok::TokenKind TokKind = getTokenKind(Loc, SM, Context);

		if (TokKind == tok::semi)
			Loc = Lexer::getLocForEndOfToken(Loc, 0, SM, Context->getLangOpts());
	}

	for (;;)
	{
//		assert(Loc.isValid());

		while (isHorizontalWhitespace(*SM.getCharacterData(Loc)))
		{
			Loc = Loc.getLocWithOffset(1);
		}

		if (isVerticalWhitespace(*SM.getCharacterData(Loc)))
		{
//			EOL, insert brace before.
			break;
		}

		tok::TokenKind TokKind = getTokenKind(Loc, SM, Context);

		if (TokKind != tok::comment)
		{
//			Non-comment token, insert brace before.
			break;
		}

		SourceLocation TokEndLoc = Lexer::getLocForEndOfToken(Loc, 0, SM, Context->getLangOpts());
		SourceRange TokRange(Loc, TokEndLoc);
		StringRef Comment = Lexer::getSourceText(CharSourceRange::getTokenRange(TokRange), SM, Context->getLangOpts());

		if (Comment.startswith("/*") && Comment.find('\n') != StringRef::npos)
		{
//			Multi-line block comment, insert brace before.
			break;
		}
//		else: Trailing comment, insert brace after the newline.

//		Fast-forward current token.
		Loc = TokEndLoc;
	}

	return Loc;
}

bool getExprString(const Expr *E, std::string &ES)
{
	SourceManager *SrcManager;

	SrcManager = &rewriter.getSourceMgr();

	SourceRange ExprRange = E->getSourceRange();
	SourceLocation StartLoc = ExprRange.getBegin();
	SourceLocation EndLoc = ExprRange.getEnd();

	if (StartLoc.isInvalid() && !StartLoc.isMacroID())
	{
		ES = "<invalid-expr>";
		return false;
	}

	int RangeSize = rewriter.getRangeSize(ExprRange);

	if (RangeSize == -1)
	{
		if (StartLoc.isMacroID())
		{
			StartLoc = SrcManager->getFileLoc(StartLoc);
			EndLoc = SrcManager->getFileLoc(ExprRange.getEnd());
			RangeSize = rewriter.getRangeSize(SourceRange(StartLoc, EndLoc));
		}
		else
		{
			SourceLocation ebloc, eeloc;

			ebloc = SrcManager->getExpansionLoc(StartLoc);
			eeloc = SrcManager->getExpansionLoc(EndLoc);

			RangeSize = rewriter.getRangeSize(SourceRange(ebloc, eeloc));

//			std::cout << "Mod RangeSize: " << RangeSize << std::endl;

			if(RangeSize == -1)
			{
				return false;
			}			
		}
	}

	const char *StartBuf = SrcManager->getCharacterData(StartLoc);

	ES.assign(StartBuf, RangeSize);

	const BinaryOperator *BinOp = dyn_cast<BinaryOperator>(E);

	// Keep the semantics of Comma operator
	if (BinOp && (BinOp->getOpcode() == BO_Comma))
	{
		ES = "(" + ES + ")";
	}

	return true;
}

SourceLocation getEndLocationFromBegin(SourceRange Range)
{
	SourceManager *SrcManager;

	SrcManager = &rewriter.getSourceMgr();

	SourceLocation StartLoc = Range.getBegin();
	SourceLocation EndLoc = Range.getEnd();
	if (StartLoc.isInvalid())
		return StartLoc;
	if (EndLoc.isInvalid())
		return EndLoc;

	if (StartLoc.isMacroID())
		StartLoc = SrcManager->getFileLoc(StartLoc);
	if (EndLoc.isMacroID())
		EndLoc = SrcManager->getFileLoc(EndLoc);

	SourceRange NewRange(StartLoc, EndLoc);
	int LocRangeSize = rewriter.getRangeSize(NewRange);
	if (LocRangeSize == -1)
		return NewRange.getEnd();

	return StartLoc.getLocWithOffset(LocRangeSize);
}

int getOffsetUntil(const char *Buf, char Symbol)
{
	int Offset = 0;
	while (*Buf != Symbol) {
		Buf++;
		if (*Buf == '\0')
			break;
		Offset++;
	}
	return Offset;
}

SourceLocation getEndLocationAfter(SourceRange Range, char Symbol)
{
	SourceManager *SrcManager;

	SrcManager = &rewriter.getSourceMgr();

	SourceLocation EndLoc = getEndLocationFromBegin(Range);

	if (EndLoc.isInvalid())
		return EndLoc;

	const char *EndBuf = SrcManager->getCharacterData(EndLoc);
	int Offset = getOffsetUntil(EndBuf, Symbol);
	Offset++;

	return EndLoc.getLocWithOffset(Offset);
}

bool addStringAfterPrintf(const CallExpr *C, const std::string &Str)
{
	SourceRange Range = C->getSourceRange();
	
	SourceLocation LocEnd = getEndLocationAfter(Range, ';');

	return !(rewriter.InsertText(LocEnd, Str));
}

bool addStringAfterVarDecl(const VarDecl *VD, const std::string &Str)
{
	SourceRange VarRange = VD->getSourceRange();
	SourceLocation LocEnd = getEndLocationAfter(VarRange, ';');

	return !(rewriter.InsertText(LocEnd, Str));
}

SourceLocation getExpansionEndLoc(SourceLocation EndLoc, ASTContext *astContext)
{
	const SourceManager &SM = astContext->getSourceManager();

	FileID FID = SM.getFileID(EndLoc);
	const SrcMgr::SLocEntry *Entry = &SM.getSLocEntry(FID);

	while (Entry->getExpansion().getExpansionLocStart().isMacroID()) {
		EndLoc = Entry->getExpansion().getExpansionLocStart();
		FID = SM.getFileID(EndLoc);
		Entry = &SM.getSLocEntry(FID);
	}

	return Entry->getExpansion().getExpansionLocEnd();
}

bool replaceExpr(const Expr *E, const std::string &ES, ASTContext *astContext)
{
	const SourceManager &SM = astContext->getSourceManager();

	SourceRange ExprRange = E->getSourceRange();

	int RangeSize = rewriter.getRangeSize(ExprRange);

//	std::cout << "RangeSize: " << RangeSize << std::endl;

	if (RangeSize == -1)
	{
		SourceLocation StartLoc = ExprRange.getBegin();
		if (SM.isMacroBodyExpansion(StartLoc))
		{
			StartLoc = SM.getFileLoc(StartLoc);
		}

		SourceLocation EndLoc = ExprRange.getEnd();

		if (SM.isMacroBodyExpansion(EndLoc) || SM.isMacroArgExpansion(EndLoc))
		{
			EndLoc = getExpansionEndLoc(EndLoc, astContext);
		}

		return !(rewriter.ReplaceText(SourceRange(StartLoc, EndLoc), ES));
	}

//	std::cout << "Replace text: " << getSourceSnippet(ExprRange.getBegin(), ExprRange.getEnd(), astContext) << std::endl;
//	std::cout << "Alt Replace text: " << getSourceSnippet(E->getBeginLoc(), E->getEndLoc(), astContext) << std::endl;
	return !(rewriter.ReplaceText(ExprRange, ES));
}

std::string getSourceSnippetAlt(SourceLocation bLoc, SourceLocation eLoc, const SourceManager &SM)
{
	// Decompose the locations into FID/Offset pairs.

	std::pair<FileID, unsigned> bLocInfo = SM.getDecomposedLoc(bLoc);

	std::pair<FileID, unsigned> eLocInfo = SM.getDecomposedLoc(eLoc);

	FileID FID = bLocInfo.first;

	unsigned bFileOffset = bLocInfo.second;

	unsigned eFileOffset = eLocInfo.second;

	unsigned length = eFileOffset - bFileOffset;

//	std::cout << "bFileOffset: " << bFileOffset << std::endl;
//	std::cout << "eFileOffset: " << eFileOffset << std::endl;
//	std::cout << "length: " << length << std::endl;

	// Get information about the buffer it points into.

	bool Invalid = false;

	const char *BufStart = SM.getBufferData(FID, &Invalid).data();

	if (Invalid)
		return std::string();

	std::string res = StringRef(BufStart + bFileOffset, length).trim().str();

//	std::cout << "String returned: " << res << std::endl;

	return res;
}

std::string getSourceSnippet(SourceLocation bLoc, SourceLocation eLoc, ASTContext *astContext)
{
	// Decompose the locations into FID/Offset pairs.

	std::pair<FileID, unsigned> bLocInfo = astContext->getSourceManager().getDecomposedLoc(bLoc);

	std::pair<FileID, unsigned> eLocInfo = astContext->getSourceManager().getDecomposedLoc(eLoc);

	FileID FID = bLocInfo.first;

	unsigned bFileOffset = bLocInfo.second;

	unsigned eFileOffset = eLocInfo.second;

	unsigned length = eFileOffset - bFileOffset;

//	std::cout << "bFileOffset: " << bFileOffset << std::endl;
//	std::cout << "eFileOffset: " << eFileOffset << std::endl;
//	std::cout << "length: " << length << std::endl;

	// Get information about the buffer it points into.

	bool Invalid = false;

	const char *BufStart = astContext->getSourceManager().getBufferData(FID, &Invalid).data();

	if (Invalid)
		return std::string();

	std::string res = StringRef(BufStart + bFileOffset, length).trim().str();

//	std::cout << "String returned: " << res << std::endl;

	return res;
}

// Handle Functions

vector<string> getAllSwitchCases(const SwitchStmt* stmt, ASTContext *astContext)
{
	vector<string> res;

	const SwitchCase* firstCase;
	SourceLocation loc1, loc2;
	string text_src;

	firstCase = stmt->getSwitchCaseList();			

	while(firstCase)
	{
		loc1 = firstCase->getKeywordLoc();	
		loc2 = firstCase->getColonLoc();	

		text_src = getSourceSnippet(loc1,loc2, astContext);

		string delim = " ";
		string case_var = "";

		auto start = 0U;
		auto end = text_src.find(delim);

		while (end != std::string::npos)
		{
			case_var = text_src.substr(start, end - start).c_str();

			start = end + delim.length();
			end = text_src.find(delim, start);
		}

		case_var = text_src.substr(start, end);

		if (case_var.compare("\'") == 0)
		{
			case_var = "\' \'";
			res.push_back(case_var);	
		}
		else if(case_var != "default")
		{
			res.push_back(case_var);	
		}

		firstCase = firstCase->getNextSwitchCase();
	}

	return res;
}

void handleCallExpr(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const CallExpr* c_expr, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	std::string macro_bodye = "";	
	std::string macro_defe = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");	

	std::string ident, fin_identifier = "", stmt_str;

	string condition;
	set<Task> set_tasks;

	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

	bool special = false;
	//std::cout << "Call Expr at line: " << current_line_num << std::endl;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

		step_num = t.step_num;

		if(t.msg == " " || t.msg == "")
		{
			if(ecount == 0)
			{
				macro_bodye = getInstrumentationCode(step_num, ecount);
			}
			else
			{
				macro_bodye += getInstrumentationCode(step_num, ecount);
			}

			ecount++;

			if(choice != 3 && choice != 30)	
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;
		}			
		else if(t.msg == " xtmp")
		{
			special = true;

			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, 1);\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
		}
		else if(!t.type) // Event Message
		{
			if(ecount == 0)
			{
				macro_bodye = getInstrumentationCode(step_num, ecount);
			}
			else
			{
				macro_bodye += getInstrumentationCode(step_num, ecount);
			}

			ecount++;

//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;
	
				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			// std::cout << "Event Message: " << t.msg << std::endl;

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
			}
			else if (choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}
			else if (choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + " , &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
			}

			std::cout << "macro_bodye: " << macro_bodye << std::endl;
		}
		else
		{
			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, 1);\n";
//				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if (choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if (choice == 5)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
		}
	}

	assert(!set_tasks.empty());
	
// 	Handling Event Messages

	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond;

	if(fin_identifier != "")
	{
		str_cond = "(" + fin_identifier + " = INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}
	else
	{
		str_cond = "INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}

//	macro_bodye += "\tSTEP = STEP + 1;\n";

	macro_defe = "int INSTR_LINE_E_" + std::to_string(current_line_num) + "(";

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(fin_identifier != "")
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn " + fin_identifier + ";\n}\n\n";
	}
	else
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
	}

	if(fin_identifier != "")
	{
		str_cond = str_cond + ")) ";
	}
	else
	{
		str_cond = str_cond + ") ";
	}

//	std::cout << "macro_defe: " << macro_defe << std::endl;
//	std::cout << "str_cond: " << str_cond << std::endl;

	int len = 0, mid = 0;

	std::string exprl_str;

	const Expr *expr = dyn_cast<CallExpr>(c_expr);
 
	if(expr != NULL)
	{
		if(loc_full.isValid()) // Macro call inserted just before the statement
		{
			if(special)
			{
				str_cond = str_cond + "; ";
				addStringAfterPrintf(c_expr, str_cond);
					outfile << macro_defe << std::endl;
			}
			else {
			if(getExprString(expr, exprl_str))
			{
				len = fin_identifier.length();

				std::sregex_iterator sc(exprl_str.begin(), exprl_str.end(), single_char);
				std::sregex_iterator end;

				if(sc == end)
				{
					std::sregex_iterator next(exprl_str.begin(), exprl_str.end(), reg_expr);

					while (next != end)
					{
						std::smatch match = *next;

						ident = match.str();

						if(ident == fin_identifier)
						{
							std::size_t found = exprl_str.find(ident);

							if (found != std::string::npos)
							{
								mid = found;

								break;
							}
						}

						next++;
					}
				}

				if(mid != 0)
				{
					exprl_str.replace(mid, len, str_cond);

					if(replaceExpr(expr, exprl_str, astContext))
					{
						outfile << macro_defe << std::endl;
					}
				}
				else
				{
					str_cond += ";";

					rewriter.ReplaceText(loc, 0, str_cond);
					outfile << macro_defe << std::endl;

					#if 0
					SourceLocation iloc = getEndLocationAfter(c_expr->getSourceRange(), ';');

					FullSourceLoc ifloc;
					ifloc = astContext->getFullLoc(iloc);

					if(ifloc.isValid())
					{
						rewriter.ReplaceText(iloc, 0, str_cond);
						outfile << macro_defe << std::endl;
					}
					#endif
				}
			}}
		}
	}
	else
	{
		str_cond += ";";

		rewriter.ReplaceText(loc, 0, str_cond);
		outfile << macro_defe << std::endl;

		#if 0
		SourceLocation iloc = getEndLocationAfter(c_expr->getSourceRange(), ';');

		FullSourceLoc ifloc;
		ifloc = astContext->getFullLoc(iloc);

		if(ifloc.isValid())
		{
			rewriter.ReplaceText(iloc, 0, str_cond);
			outfile << macro_defe << std::endl;
		}
		#endif
	}

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

void handleConditionalOp(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const ConditionalOperator* Op, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ccount = 0;
	int ecount = 0;
	std::string macro_bodyc = "";	
	std::string macro_bodye = "";	
	std::string macro_defc = "";

	const Expr* cond = NULL;

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");

	std::string ident, fin_identifier = "", stmt_str;

	string condition;
	set<Task> set_tasks;

	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

//	std::cout << "Conditional Operator at line: " << current_line_num << std::endl;

//	bool control_messages = false;
//	bool empty_messages = false;


	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);
	outfile.close();

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

//		assert(t.type); // Only control messages

		step_num = t.step_num;
		
		if(t.msg == " " || t.msg == "")
		{
			if(ecount == 0)
			{
				macro_bodye = getInstrumentationCode(step_num, ecount);
			}
			else
			{
				macro_bodye += getInstrumentationCode(step_num, ecount);
			}

			ecount++;

			if(choice != 3 && choice != 30)	
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;
		}
		else if(!t.type) // Event Message
		{
			if(ecount == 0)
			{
				macro_bodye = getInstrumentationCode(step_num, ecount);
			}
			else
			{
				macro_bodye += getInstrumentationCode(step_num, ecount);
			}

			ecount++;

//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

//			std::cout << "Event Message: " << t.msg << std::endl;

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}

//			std::cout << "macro_bodye: " << macro_bodye << std::endl;
		}
		else if(t.type) // Control Message
		{
//			std::cout << "Control Message: " << t.msg << std::endl;

//			control_messages = true;
			
			if(ccount == 0)
			{
				macro_bodyc = getInstrumentationCode(step_num, ccount);
			}
			else
			{
				macro_bodyc += getInstrumentationCode(step_num, ccount);
			}

			ccount++;


			cond = Op->getCond();			

			#if 0
			if(cond == NULL)
			{
				continue;
			}
			#endif

			if(t.msg == " ? condition is true")
			{
//				std::cout << "Cond True Branch" << std::endl;

				if(choice == 1)
				{
					macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
//					macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}	
				else if(choice == 4)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, XY);\n" + macro_bodyc;
//					macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
				}
				else if(choice == 5)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", XY);\n" + macro_bodyc;
				}
				else if(choice == 2) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}	
				else if(choice == 20) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}
			else if(t.msg == " ? condition is false")
			{
//				std::cout << "Cond False Branch" << std::endl;

				if(choice == 1)
				{
					macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) +  ", ++STEP, !XY);\n";
//					macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 4)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) +  ", STEP, !XY);\n" + macro_bodyc;
//					macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) +  ", ++STEP, !XY);\n";
				}
				else if(choice == 5)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", !XY);\n" + macro_bodyc;
				}
				else if(choice == 2) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 20) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}

//			std::cout << "macro_bodyc: " << macro_bodyc << std::endl;
		}
	}

	assert(!set_tasks.empty());

	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond = "INSTR_LINE_EC_" + std::to_string(current_line_num) + "(";

	raw_string_ostream stream(condition);

	string type_str;

	if(cond != NULL)
	{
		cond->printPretty(stream, NULL, PrintingPolicy(LangOptions()));
		stream.flush();

		if(condition == "0")
		{
			condition  = "";
			type_str = "int ";
		}
		else
		{
			const clang::QualType qt = cond->getType();
			type_str = qt.getAsString(PrintingPolicy(LangOptions()));
			type_str += " ";
		}
	}
	else
	{
		condition  = "";

		type_str = "int ";
	}

//	std::cout << "Cond Op condition: " << condition << std::endl;

	macro_defc = type_str + "INSTR_LINE_EC_" + std::to_string(current_line_num) + "(";

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defc += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defc += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(condition == "")
	{
		str_cond = str_cond + ")";
		macro_defc = macro_defc + ")\n{\n" + macro_bodye + macro_bodyc + "\treturn 0;\n}\n\n";
	}	
	else if(identifiers.size() > 0)
	{
		str_cond = str_cond + ", " + condition + ")";
		macro_defc = macro_defc + ", " + type_str + "XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";

//		macro_defc = macro_defc + ", int XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";
	}
	else
	{
		str_cond = str_cond + condition + ")";
		macro_defc = macro_defc + type_str + "XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";

//		macro_defc = macro_defc + "int XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";
	}

//	std::cout << "Conditional Operator at line: " << current_line_num << std::endl;
//	std::cout << "macro_defc: " << macro_defc << std::endl;
//	std::cout << "str_cond: " << str_cond << std::endl;

	if(cond != NULL)
	{
		if(replaceExpr(cond, str_cond, astContext))
		{
//			std::cout << "hey Der -- here: " << str_cond << std::endl;

			outfile << macro_defc << std::endl;
		}
	}
	else
	{
//			std::cout << "hey Der -- not cool: " << str_cond << std::endl;
	}

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

void handleVarDecl(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const VarDecl* decl, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	std::string macro_bodye = "";	
	std::string macro_defe = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");

	std::string ident, fin_identifier = "", stmt_str;

	set<Task> set_tasks;

	const clang::QualType qt = decl->getType();
//        const clang::Type* type = qt.getTypePtr();

//	std::cout << QualType::getAsString(qt.split()) << std::endl;

	string type_str;
//	raw_string_ostream stream(type_str);

//	TypePrinter printer(PrintingPolicy(LangOptions()), 0);
//	printer->print(qt, stream, type_str);

	type_str = qt.getAsString(PrintingPolicy(LangOptions()));

//	std::cout << "VarDecl at line: " << current_line_num << std::endl;

//	std::cout << "Type Str: " << type_str << std::endl;
//	std::cout << "Other call " << decl->getQualifiedNameAsString() << std::endl;

//	type->printPretty(stream, NULL, PrintingPolicy(LangOptions()));
//	type->print(stream);
	
//	std::cout << "Type Str: " << type_str << std::endl;

//	std::cout << "Type: "
//                      << decl->getQualifiedNameAsString() << " "
//                      << decl->getName().str() << "' in '"
//                      << "is Builtintype = " << type->isBuiltinType() << " "
//                      << std::endl << std::endl;


	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

//	bool event_messages = false;
//	bool empty_messages = false;

	bool special = false;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

//		assert(!t.type); // Only Event Messages

		step_num = t.step_num;

		if(ecount == 0)
		{
			macro_bodye = getInstrumentationCode(step_num, ecount);
		}
		else
		{
			macro_bodye += getInstrumentationCode(step_num, ecount);
		}

		ecount++;

		if(t.msg == " " || t.msg == "")
		{
			if(choice != 3 && choice != 30)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;
		}
		#if 0
		else if(t.msg == " xtmp")
		{
			special = true;

			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, true);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", true);\n" + macro_bodye;
			}
		}
		#endif
		else if(!t.type) // Event Message
		{
//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);


				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) +  ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) +  ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) +  ", ++STEP, " + t.msg + ");\n";
			}
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
		}
		else
		{
			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, 1);\n";
//				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
		}
	}

	assert(!set_tasks.empty());
	
// 	Handling Event Messages

	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond = " INSTR_LINE_E_" + std::to_string(current_line_num) + "(";

	macro_defe = "int INSTR_LINE_E_" + std::to_string(current_line_num) + "(";

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(fin_identifier != "")
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn " + fin_identifier + ";\n}\n\n";
	}
	else
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
	}

	str_cond = str_cond + ");";

	if(loc_full.isValid()) // Macro call inserted just before the statement
	{
		if(!special)
		{
			addStringAfterVarDecl(decl, str_cond);
		}
		else
		{
			const Stmt&  currentStmt = *dStmt;
			const Stmt* parentStmt = NULL;

			const auto& parents  = astContext->getParents(currentStmt);
			auto it =astContext->getParents(currentStmt).begin();

			if(it != astContext->getParents(currentStmt).end())
			{
				if (!parents.empty())
				{
					assert(parents.size() == 1);

					parentStmt =  parents[0].get<Stmt>();
				}

			}

			if(parentStmt != NULL)
			{
				assert((isa<clang::CompoundStmt>(parentStmt)));

				const CompoundStmt* ps = dyn_cast<CompoundStmt>(parentStmt);

				int i = 0;

				Stmt* stmt;

				for (auto *I : ps->body())
				{
					i++;
					stmt = I;

					if(i == 1)
						break;
				}

				if(stmt != NULL)
				{
					SourceLocation new_loc = getEndLocationAfter(stmt->getSourceRange(), ';');

					FullSourceLoc new_floc;
					new_floc = astContext->getFullLoc(new_loc);

					if(new_floc.isValid())
					{
						rewriter.ReplaceText(new_loc, 0, str_cond);
					}
				}
			}

			#if 0


//			Stmt::child_iterator it = dStmt->child_begin();
			auto it = dStmt->child_begin();

			ParentMap &PM = astContext->getParentMap();

			Stmt* p_stmt = PM.getParent(dStmt);

//			it++;

			if(it != NULL)
			{
				const Stmt* stmt = *it;

				if(stmt != NULL)
				{
					SourceLocation new_loc = getEndLocationAfter(stmt->getSourceRange(), ';');

					FullSourceLoc new_floc;
					new_floc = astContext->getFullLoc(new_loc);

					if(new_floc.isValid())
					{
						rewriter.ReplaceText(new_loc, 0, str_cond);
					}
				}
			}
			#endif

		}

		outfile << macro_defe << std::endl;
	}

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

void handleUnaryOp(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const UnaryOperator* Op, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	std::string macro_bodye = "";	
	std::string macro_defe = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");

	std::string ident, fin_identifier = "", stmt_str;

	set<Task> set_tasks;

//	std::cout << "Unary at line: " << current_line_num << std::endl;

	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

//	bool event_messages = false;
//	bool empty_messages = false;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

//		assert(!t.type); // Only Event Messages

		step_num = t.step_num;

		if(ecount == 0)
		{
			macro_bodye = getInstrumentationCode(step_num, ecount);
		}
		else
		{
			macro_bodye += getInstrumentationCode(step_num, ecount);
		}

		ecount++;

		if(t.msg == " " || t.msg == "")
		{
			if(choice != 3 && choice != 30)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;
		}
		else if(!t.type) // Event Message
		{
//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
		}
		else
		{
			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, 1);\n";
//				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
		}
	}

	assert(!set_tasks.empty());
	
// 	Handling Event Messages

	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond;

	if(fin_identifier != "")
	{
		str_cond = "(" + fin_identifier + " = INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}
	else
	{
		str_cond = "INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}

	macro_defe = "int INSTR_LINE_E_" + std::to_string(current_line_num) + "(";// + macro_body;

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}		

		pcount++;
	}

	if(fin_identifier != "")
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn " + fin_identifier + ";\n}\n\n";
	}
	else
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
	}

	if(fin_identifier != "")
	{
		str_cond = str_cond + ")) ";
	}
	else
	{
		str_cond = str_cond + ") ";
	}

	int len = 0, mid = 0;

	Expr* exprl = Op->getSubExpr();

	std::string exprl_str;

	if(exprl)
	{
		if(loc_full.isValid()) // Macro call inserted just before the statement
		{
			if(getExprString(exprl, exprl_str))
			{
				len = fin_identifier.length();

				std::sregex_iterator sc(exprl_str.begin(), exprl_str.end(), single_char);
				std::sregex_iterator end;

				if(sc == end)
				{
					std::sregex_iterator next(exprl_str.begin(), exprl_str.end(), reg_expr);

					while (next != end)
					{
						std::smatch match = *next;

						ident = match.str();

						if(ident == fin_identifier)
						{
							std::size_t found = exprl_str.find(ident);

							if (found != std::string::npos)
							{
								mid = found;

								break;
							}
						}

						next++;
					}
				}

				if(mid != 0)
				{
					exprl_str.replace(mid, len, str_cond);

					if(replaceExpr(exprl, exprl_str, astContext))
					{
						outfile << macro_defe << std::endl;
					}
				}
				else
				{
					str_cond += ";";

					SourceLocation iloc = getEndLocationAfter(Op->getSourceRange(), ';');

					FullSourceLoc ifloc;
					ifloc = astContext->getFullLoc(iloc);

					if(ifloc.isValid())
					{
						rewriter.ReplaceText(iloc, 0, str_cond);
						outfile << macro_defe << std::endl;
					}
				}
			}
		}
	}
	else
	{
		str_cond += ";";

		SourceLocation iloc = getEndLocationAfter(Op->getSourceRange(), ';');

		FullSourceLoc ifloc;
		ifloc = astContext->getFullLoc(iloc);

		if(ifloc.isValid())
		{
			rewriter.ReplaceText(iloc, 0, str_cond);
			outfile << macro_defe << std::endl;
		}
	}

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

int checkSubExpr(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const Expr* expr, ASTContext *astContext)
{
	std::string ae_str = "";

	expr = expr->IgnoreParens();

	if(expr != NULL)
	{
		if(const ParenExpr *pexpr = dyn_cast<ParenExpr>(expr)) 
		{
//			std::cout << "Paren expr" << std::endl;

			if(pexpr)
			{
				expr = pexpr->getSubExpr();

				#if 0
				if(expr && getExprString(expr, ae_str))
				{
					std::cout << "Expr without parens: " << ae_str << std::endl;
				}
				#endif
			}
		}

		if (isa<clang::ConditionalOperator>(expr))
		{
//			std::cout << "Conditional Operator" << std::endl;

			return 1;
		}
		else if (isa<clang::UnaryOperator>(expr))
		{
//			std::cout << "Unary Operator" << std::endl;

			return 2;
		}
		else if (isa<clang::BinaryOperator>(expr))
		{
			return 3;
		}
		else
		{
			return 0;
		}
	}

	return -1;
}

void checkWithinBinaryOp(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const BinaryOperator* Op, ASTContext *astContext)
{
	const Expr* expr;

	if(Op->isAssignmentOp())
	{
		expr = Op->getRHS();
	}
	else	
	{
		expr = Op->getLHS();
	}
					
	const Expr* prev_expr = NULL;
	std::string ae_str = "";

	while(expr != NULL)
	{
		if(getExprString(expr, ae_str))
		{
//			std::cout << "Expr: " << ae_str << std::endl;

			expr = expr->IgnoreParens();
		}


		int type = checkSubExpr(loc, loc_full, current_line_num, expr, astContext);

		if(type == 1)
		{
			const ConditionalOperator* cOp = (const ConditionalOperator*) expr;  

			handleConditionalOp(loc, loc_full, current_line_num, cOp, astContext);

			return;
		}
		else if(type == 2)
		{
			const UnaryOperator* uOp = (const UnaryOperator*) expr;  

			handleUnaryOp(loc, loc_full, current_line_num, uOp, astContext);

			return;
		}
		else if(type == 3)
		{
			Op = (const BinaryOperator*) expr;

			return checkWithinBinaryOp(loc, loc_full, current_line_num, Op, astContext);
		}
		else if (type == 0 || type == -1)
		{
//			std::cout << "RHS" << std::endl;

			expr = Op->getRHS();
		
			if(prev_expr == expr)
			{
				break;
			}
		}
		else
		{
//			std::cout << "Terminate Loop" << std::endl;

			expr = NULL;
		}

		prev_expr = expr;
	}

	handleBinaryOp(loc, loc_full, current_line_num, Op, astContext);
}

bool specialPrintf(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const CallExpr* c_expr, ASTContext *astContext)
{
	std::string expr_str, ae_str;
        if(getExprString(c_expr, expr_str))
        {
		if(expr_str != "printf")
		{
			int num_args = c_expr->getNumArgs();

			if(num_args == 1)
			{	
				const Expr* expr = c_expr->getArg(0);

				if(expr == NULL)
				{
					return false;
				}

				if(getExprString(expr, ae_str))
				{
					if(ae_str == "xtmp")
						return true;
				}
			}
		}
	}

	return false;
}


void checkWithinCallExpr(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const CallExpr* c_expr, ASTContext *astContext)
{
	const Expr* expr;
	std::string ae_str = "";
	const BinaryOperator* Op;

	int num_args = c_expr->getNumArgs();
	int type;


	for(int i = 0; i < num_args; i++)
	{
		expr = c_expr->getArg(i);

		if(expr == NULL)
		{
			continue;
		}

		if(getExprString(expr, ae_str))
		{
//			std::cout << "Expr: " << ae_str << std::endl;

			expr = expr->IgnoreParens();
		}

		type = checkSubExpr(loc, loc_full, current_line_num, expr, astContext);

		if(type == 1)
		{
			const ConditionalOperator* cOp = (const ConditionalOperator*) expr;  

			handleConditionalOp(loc, loc_full, current_line_num, cOp, astContext);

			return;
		}
		else if(type == 2)
		{
			const UnaryOperator* uOp = (const UnaryOperator*) expr;  

			handleUnaryOp(loc, loc_full, current_line_num, uOp, astContext);

			return;
		}
		else if(type == 3)
		{
			Op = (const BinaryOperator*) expr;

			return checkWithinBinaryOp(loc, loc_full, current_line_num, Op, astContext);
		}
		else if (type == 0 || type == -1)
		{
			continue;	
		}
	}

	

	handleCallExpr(loc, loc_full, current_line_num, c_expr, astContext);
}


void handleBinaryOp(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const BinaryOperator* Op, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	std::string macro_bodye = "";	
	std::string macro_defe = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");

	std::string ident, fin_identifier = "", stmt_str;

	set<Task> set_tasks;

//	std::cout << "Binary at line: " << current_line_num << std::endl;

	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

//	std::cout << "Inside handleBinaryOp" << std::endl;

//	bool event_messages = false;
//	bool empty_messages = false;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

//		assert(!t.type); // Only Event Messages

		step_num = t.step_num;

		if(ecount == 0)
		{
			macro_bodye = getInstrumentationCode(step_num, ecount);
		}
		else
		{
			macro_bodye += getInstrumentationCode(step_num, ecount);
		}

		ecount++;

		if(t.msg == " " || t.msg == "")
		{
			if(choice != 3 && choice != 30)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			std::cout << "Message empty" << std::endl;
//			std::cout << "macro_bodye: " << macro_bodye << std::endl;

//			empty_messages = true;
		}
		else if(!t.type) // Event Message
		{
//			event_messages = true;
			std::cout << "(1)Event Message for step: " << step_num << std::endl;
			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

//					std::cout << "Ident: " << ident << std::endl;

//modify 26.1.7
					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}	
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
				
			}
			else if(choice == 2) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
		}
		else
		{
			std::cout << "(1)Other Message for step: " << step_num << std::endl;
			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, 1);\n";
//				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}	
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
		}
	}

	assert(!set_tasks.empty());
	
// 	Handling Event Messages

	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond;


	if(fin_identifier != "")
	{
		#if 0
		if (Op->isAssignmentOp())
		{
			str_cond = "INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
		}
		else
		#endif
		{
			str_cond = "(" + fin_identifier + " = INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
		}
	}
	else
	{
		str_cond = "INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}

//	macro_bodye += "\tSTEP = STEP + 1;\n";

	macro_defe = "int INSTR_LINE_E_" + std::to_string(current_line_num) + "(";

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";
	
			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(fin_identifier != "")
	{
		#if 0
		if (Op->isAssignmentOp())
		{
			macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
		}
		else
		#endif
		{
			macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn " + fin_identifier + ";\n}\n\n";
		}
	}
	else
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
	}

	if(fin_identifier != "")
	{
		#if 0
		if (Op->isAssignmentOp())
		{
			str_cond = str_cond + ") ";
		}
		else
		#endif
		{
			str_cond = str_cond + ")) ";
		}
	}
	else
	{
		str_cond = str_cond + ") ";
	}

//	std::cout << "macro_defe: " << macro_defe << std::endl;
//	std::cout << "str_cond: " << str_cond << std::endl;

	int len = 0, mid = -1;

	Expr* exprl = Op->getLHS();
	Expr* exprr = Op->getRHS();

	std::string exprl_str, exprr_str;

	if(exprl && exprr)
	{
		if(loc_full.isValid()) // Macro call inserted just before the statement
		{
			if(getExprString(exprl, exprl_str) && getExprString(exprr, exprr_str))
			{
				len = fin_identifier.length();

//				std::cout << "fin_identifier: " << fin_identifier << std::endl;
//				std::cout << "len: " << len << std::endl;

				std::sregex_iterator sc(exprl_str.begin(), exprl_str.end(), single_char);
				std::sregex_iterator end;

				if(sc == end)
				{
					std::sregex_iterator next(exprl_str.begin(), exprl_str.end(), reg_expr);

					//				std::cout << "Left Expr: " << exprl_str << std::endl;
					//				std::cout << "Right Expr: " << exprr_str << std::endl;

					while (next != end)
					{
						std::smatch match = *next;

						ident = match.str();

						//					std::cout << "First Loop: " << ident << std::endl;

						if(ident == fin_identifier)
						{
							//						std::cout << "Found a match" << std::endl;

							std::size_t found = exprl_str.find(ident);

							//						std::cout << "found = " << found << std::endl;

							if (found != std::string::npos)
							{
								mid = found;

								break;
							}
						}

						next++;
					}
			}

//				std::cout << "First mid: " << mid << std::endl;

				if(mid != -1)
				{
					if (!Op->isAssignmentOp())
					{	
//						SourceLocation lloc = exprl->getExprLoc();

//						unsigned int lenl = exprl_str.length();

						exprl_str.replace(mid, len, str_cond);

//						rewriter.ReplaceText(lloc, lenl, exprl_str);	

						if(replaceExpr(exprl, exprl_str, astContext))
						{
//							std::cout << "Here 1, replace with: " << exprl_str << std::endl;

							outfile << macro_defe << std::endl;
						}
					}
					else
					{
						str_cond = " " + str_cond + ";";

						SourceLocation new_loc = getEndLocationAfter(exprr->getSourceRange(), ';');

						FullSourceLoc new_floc;
						new_floc = astContext->getFullLoc(new_loc);
			
						if(new_floc.isValid())
						{
							rewriter.ReplaceText(new_loc, 0, str_cond);
							outfile << macro_defe << std::endl;
						}
					}
				}
				else
				{
					mid = -1;

					std::sregex_iterator sc(exprr_str.begin(), exprr_str.end(), single_char);
					std::sregex_iterator end;

					if(sc == end)
					{
						std::sregex_iterator next(exprr_str.begin(), exprr_str.end(), reg_expr);

						while (next != end)
						{
							std::smatch match = *next;

							ident = match.str();

							//						std::cout << "Second Loop: " << ident << std::endl;

							if(ident == fin_identifier)
							{
								std::size_t found = exprr_str.find(ident);

								if (found != std::string::npos)
								{
									mid = found;

									break;
								}
							}

							next++;
						}
					}

//					std::cout << "Second mid: " << mid << std::endl;

					if(mid != -1)
					{
						exprr_str.replace(mid, len, str_cond);

						if(replaceExpr(exprr, exprr_str, astContext))
						{
//							std::cout << "Here 2, replace with: " << exprr_str << std::endl;

							outfile << macro_defe << std::endl;
						}
					}
					else
					{
						str_cond += ";";
//						std::cout << "Here 3, replace with: " << str_cond << std::endl;

						SourceLocation iloc = getEndLocationAfter(Op->getSourceRange(), ';');

						FullSourceLoc ifloc;
						ifloc = astContext->getFullLoc(iloc);
			
						if(ifloc.isValid())
						{
							rewriter.ReplaceText(iloc, 0, str_cond);
							outfile << macro_defe << std::endl;
						}
					}
				}
			}
		}
	}
	else
	{
		str_cond += ";";
//		std::cout << "Here 4, replace with: " << str_cond << std::endl;

		SourceLocation iloc = getEndLocationAfter(Op->getSourceRange(), ';');

		FullSourceLoc ifloc;
		ifloc = astContext->getFullLoc(iloc);

		if(ifloc.isValid())
		{
			rewriter.ReplaceText(iloc, 0, str_cond);
			outfile << macro_defe << std::endl;
		}
	}

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

void handleStmt(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const Stmt *stmt, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	int ccount = 0;
	std::string macro_bodye = "";	
	std::string macro_bodyc = "";	
	std::string macro_defe = "";
	std::string macro_defc = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");	

	std::string ident, fin_identifier = "", stmt_str;

	string condition;
	std::string str_cond = "INSTR_LINE_EC_" + std::to_string(current_line_num) + "(";
	string type_str;
	const Expr* cond = NULL;

	bool cond_found = false;

	set<Task> set_tasks;

	if(adjust == 1)
	{
		current_line_num--;
	}
		
	set_tasks = taskMap[current_line_num];

//	bool event_messages = false;
//	bool control_messages = false;
//	bool empty_messages = false;

	// std::cout << "Handle Stmt at " << current_line_num << std::endl;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

		step_num = t.step_num;

//		std::cout << "Inside handleStmt for-loop" << std::endl;

		if(t.msg == " " || t.msg == "")
		{
//			std::cout << "Empty Message for step: " << step_num << std::endl;

			if(ecount == 0)
			{
				macro_bodye = getInstrumentationCode(step_num, ecount);
			}
			else
			{
				macro_bodye += getInstrumentationCode(step_num, ecount);
			}

			if(choice != 3 && choice != 30)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;

			ecount++;

			if(const IfStmt *ifstmt = dyn_cast<IfStmt>(stmt)) 
			{
				cond = ifstmt->getCond();
			}
			else if(const ForStmt *forstmt = dyn_cast<ForStmt>(stmt))
			{
				cond = forstmt->getCond();
			}
			else if (const WhileStmt *whilestmt = dyn_cast<WhileStmt>(stmt)) 
			{
				cond = whilestmt->getCond();
			}
			else if (const DoStmt *dowhilestmt = dyn_cast<DoStmt>(stmt)) 
			{
				cond = dowhilestmt->getCond();
			}
			else if(const SwitchStmt *switchstmt = dyn_cast<SwitchStmt>(stmt))
			{
				cond = switchstmt->getCond();
			}
			else // Assignment/Sub-Assignment
			{ }
	
			raw_string_ostream stream(condition);

			if(!cond_found)
			{
				if(cond != NULL)
				{
					cond->printPretty(stream, NULL, PrintingPolicy(LangOptions()));
					stream.flush();

					if(condition == "0")
					{
						condition  = "";
						type_str = "int ";
					}
					else
					{
						const clang::QualType qt = cond->getType();
						type_str = qt.getAsString(PrintingPolicy(LangOptions()));
						type_str += " ";
					}
				}
				else
				{
					condition  = "";

					type_str = "int ";
				}
			}

			cond_found = true;

		}
		else if(!t.type) // Event Message
		{
			// std::cout << "Event Message" << std::endl;
			// std::cout << "Event Message for step: " << step_num << std::endl;

			if(ecount == 0)
			{
				macro_bodye = getInstrumentationCode(step_num, ecount);
			}
			else
			{
				macro_bodye += getInstrumentationCode(step_num, ecount);
			}

			ecount++;

			if(const IfStmt *ifstmt = dyn_cast<IfStmt>(stmt)) 
			{
				cond = ifstmt->getCond();
			}
			else if(const ForStmt *forstmt = dyn_cast<ForStmt>(stmt))
			{
				cond = forstmt->getCond();
			}
			else if (const WhileStmt *whilestmt = dyn_cast<WhileStmt>(stmt)) 
			{
				cond = whilestmt->getCond();
			}
			else if (const DoStmt *dowhilestmt = dyn_cast<DoStmt>(stmt)) 
			{
				cond = dowhilestmt->getCond();
			}
			else if(const SwitchStmt *switchstmt = dyn_cast<SwitchStmt>(stmt))
			{
				cond = switchstmt->getCond();
			}
			else // Assignment/Sub-Assignment
			{ }

			raw_string_ostream stream(condition);

			if(!cond_found)
			{
				if(cond != NULL)
				{
					cond->printPretty(stream, NULL, PrintingPolicy(LangOptions()));
					stream.flush();

					if(condition == "0")
					{
						condition  = "";
						type_str = "int ";
					}
					else
					{
						const clang::QualType qt = cond->getType();
						type_str = qt.getAsString(PrintingPolicy(LangOptions()));
						type_str += " ";
					}
				}
				else
				{
					condition  = "";

					type_str = "int ";
				}
			}

			cond_found = true;

//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
		}
		else if(t.type) //Control Message
		{
//			std::cout << "Control Message" << std::endl;
			// std::cout << "Control Message for step: " << step_num << std::endl;

			if(ccount == 0)
			{
				macro_bodyc = getInstrumentationCode(step_num, ccount);
			}
			else
			{
				macro_bodyc += getInstrumentationCode(step_num, ccount);
			}

			ccount++;

			// std::cout << "macro_bodyc: " << macro_bodyc << std::endl;

//			control_messages = true;

			if(const IfStmt *ifstmt = dyn_cast<IfStmt>(stmt)) 
			{
				cond = ifstmt->getCond();
			}
			else if(const ForStmt *forstmt = dyn_cast<ForStmt>(stmt))
			{
				cond = forstmt->getCond();
			}
			else if (const WhileStmt *whilestmt = dyn_cast<WhileStmt>(stmt)) 
			{
				cond = whilestmt->getCond();
			}
			else if (const DoStmt *dowhilestmt = dyn_cast<DoStmt>(stmt)) 
			{
				cond = dowhilestmt->getCond();
			}
			else if(const SwitchStmt *switchstmt = dyn_cast<SwitchStmt>(stmt))
			{
				cond = switchstmt->getCond();
			}
			else // Assignment/Sub-Assignment
			{ }

			raw_string_ostream stream(condition);

			if(!cond_found)
			{
				if(cond != NULL)
				{
					cond->printPretty(stream, NULL, PrintingPolicy(LangOptions()));
					stream.flush();

					if(condition == "0")
					{
						condition  = "";
						type_str = "int ";
					}
					else
					{
						const clang::QualType qt = cond->getType();
						type_str = qt.getAsString(PrintingPolicy(LangOptions()));
						type_str += " ";
					}
				}
				else
				{
					condition  = "";

					type_str = "int ";
				}
			}

			cond_found = true;
			
			#if 0
			if(cond == NULL)
			{
				continue;
			}
			#endif

//			std::cout << "Control Message at line " << current_line_num << " is " << t.msg << std::endl;

			if(t.msg == " Taking false branch")
			{
				// std::cout << "False Branch" << std::endl;

				if(choice == 1)
				{
					macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, !XY);\n";
//					macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 4)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, !XY);\n" + macro_bodyc;
//					macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, !XY);\n";
				}
				else if(choice == 5)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", !XY);\n" + macro_bodyc;
				}
				else if(choice == 2)// For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 20)// For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}
			else if(t.msg == " Taking true branch")
			{
				//std::cout << "True Branch" << std::endl;

				if(choice == 1)
				{
					macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
//					macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "XY, &assume_fail_count); \n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 4)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, XY);\n" + macro_bodyc;
//					macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
				}
				else if(choice == 5)
				{
					macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", XY);\n" + macro_bodyc;
				}
				else if(choice == 2)// For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count); \n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 20)// For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}
			else if(t.msg == " ? condition is true")
			{
//				std::cout << "True Branch" << std::endl;

				if(choice == 1)
				{
					if(condition == "")
					{
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, 1);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "true, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
					else
					{
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
				}	
				else if(choice == 4)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, true);\n";
					}
					else
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, XY);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
					}
				}
				else if(choice == 5)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1);\n" + macro_bodyc;
					}
					else
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", XY);\n" + macro_bodyc;
					}
				}
				else if(choice == 2) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}	
				else if(choice == 20) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}
			else if(t.msg == " ? condition is false")
			{
				if(choice == 1)
				{
					if(condition == "")
					{
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, 1);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "true, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
					else
					{	
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, !XY);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
				}
				else if(choice == 4)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, true);\n";
					}
					else
					{	
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, !XY);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, !XY);\n";
					}
				}
				else if(choice == 5)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1);\n" + macro_bodyc;
					}
					else
					{	
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", !XY);\n" + macro_bodyc;
					}
				}
				else if(choice == 2) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 20) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}
			else if(t.msg == " Loop condition is true")
			{
//				std::cout << "Loop condition is true" << std::endl;

				if(choice == 1)
				{
					if(condition == "")
					{
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, 1);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "true, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
					else
					{
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
				}
				else if(choice == 4)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, true);\n";
					}
					else
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, XY);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY);\n";
					}
				}
				else if(choice == 5)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1);\n" + macro_bodyc;
					}
					else
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", XY);\n" + macro_bodyc;
					}
				}
				else if(choice == 2) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 20) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(!XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}
			else if(t.msg == " Loop condition is false")
			{
				if(choice == 1)
				{
					if(condition == "")
					{
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, 1);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "true, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
					else
					{
						macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, !XY);\n";
//						macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
					}
				}
				else if(choice == 4)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, true);\n";
					}
					else
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, !XY);\n" + macro_bodyc;
//						macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, !XY);\n";
					}
				}
				else if(choice == 5)
				{
					if(condition == "")
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1);\n" + macro_bodyc;
					}
					else
					{
						macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", !XY);\n" + macro_bodyc;
					}
				}
				else if(choice == 2) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 3)
				{
					macro_bodyc += "\t\t\t" + klee_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 10)
				{
					macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 20) // For k-limited klee_assume fail
				{
					macro_bodyc += "\t{\n\t\tif(XY)\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
				}
				else if(choice == 30)
				{
					macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "!XY, &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
				}
			}
			else
			{
				const SwitchStmt *switchstmt;

				//std::cout << "Switch Case" << std::endl;

				string delim = " ";
				string case_var = "";

				auto start = 0U;
				auto end = t.msg.find(delim);

				//std::cout << line << std::endl;
				bool found_case = false;

				while (end != std::string::npos)
				{
					case_var = t.msg.substr(start, end - start).c_str();

					if(case_var == "Case")
					{
						found_case = true;
						switchstmt = dyn_cast<SwitchStmt>(stmt);
					}

					start = end + delim.length();
					end = t.msg.find(delim, start);
				}

				case_var = t.msg.substr(start, end);

				if(found_case)
				{
					if(case_var != "default")
					{
						std::sregex_iterator sc(case_var.begin(), case_var.end(), single_char);

						std::sregex_iterator end;

						if(sc == end)
						{
							std::sregex_iterator next(case_var.begin(), case_var.end(), reg_expr);

							while (next != end)
							{
								std::smatch match = *next;

								ident = match.str();

								if(ident != "NULL" && ident != "true" && ident != "false")
								{
									if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
									{
										identifiers.push_back(ident);
									}
								}

								next++;
							}
						}	

						if(choice == 1)
						{
							macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY == " + case_var + ");\n";
//							macro_bodyc += "\t{\n\t\t" + klee_o_t_code + "XY == " + case_var + ", &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
						}
						else if(choice == 4)
						{
							macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, XY == " + case_var + ");\n" + macro_bodyc;
//							macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY == " + case_var + ");\n";
						}
						else if(choice == 5)
						{
							macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", XY == " + case_var + ");\n" + macro_bodyc;
						}
						else if(choice == 2) // For k-limited klee_assume fail
						{
							macro_bodyc += "\t{\n\t\tif(XY != " + case_var + ")\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
						}
						else if(choice == 3)
						{
							macro_bodyc += "\t\t\t" + klee_o_t_code + "XY == " + case_var + ", &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
						}
						else if(choice == 10)
						{
							macro_bodyc += "\t{\n\t\t" + klee_sa_o_t_code + "XY == " + case_var + ", &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
						}
						else if(choice == 20) // For k-limited klee_assume fail
						{
							macro_bodyc += "\t{\n\t\tif(XY != " + case_var + ")\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
						}
						else if(choice == 30)
						{
							macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "XY == " + case_var + ", &assume_fail_count);\n\t\tSTEP++;\n\t}\n";
						}
					}
					else // Handling default case
					{
						vector<string> all_cases = getAllSwitchCases(switchstmt, astContext);
						string all_klee_calls = "";

						unsigned int all_cases_size = all_cases.size();

						std::string comp_cond = "";

						for(unsigned int ac = 0; ac < all_cases_size; ac++)
						{
//							std::cout << "Case: " << all_cases.at(ac) << std::endl;

							if(ac == (all_cases_size-1))
							{
								comp_cond += "XY != " + all_cases.at(ac);

//								std::cout << "Last Comp Cond: " << comp_cond << std::endl;
							}
							else
							{
								comp_cond += "XY != " + all_cases.at(ac) + " & ";

//								std::cout << "Non-last Comp Cond: " << comp_cond << std::endl;
							}
						}

//						std::cout << "Final Comp Cond: " << comp_cond << std::endl;

						if(choice == 1)
						{
							macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + comp_cond + ");\n";
						}
						else if(choice == 4)
						{
							macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + comp_cond + ");\n" + macro_bodyc;
//							macro_bodyc += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + comp_cond + ");\n";
						}
						else if(choice == 5)
						{
							macro_bodyc = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + comp_cond + ");\n" + macro_bodyc;
						}	

						#if 0
						if(choice != 3 && choice != 30)
						{
							macro_bodyc += "\t{\n";
						}
						else
						{
							macro_bodyc += "\t\t{\n";
						}

						if(choice == 2 || choice == 20)
						{
							macro_bodyc += "\t\tif("; 
						}
		
						unsigned int all_cases_size = all_cases.size();

//						for(vector<string>::iterator cit = all_cases.begin(); cit != all_cases.end(); cit++)
						for(unsigned int ac = 0; ac < all_cases_size; ac++)
						{
							if(choice == 1)
							{
								if(ac == (all_cases_size-1))
								{
									macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, XY != " + all_cases.at(ac) + ");\n";
								}
								else
								{
									macro_bodyc += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, XY != " + all_cases.at(ac) + ");\n";
								}
//								macro_bodyc += "\t\t" + klee_o_t_code + "XY != " + all_cases.at(ac) + ", &assume_fail_count);\n";
							}
							else if(choice == 2)// For k-limited klee_assume fail
							{
								if(ac != all_cases_size - 1)
								{
									macro_bodyc += "XY == " + all_cases.at(ac) + " || ";
								}
								else
								{
									macro_bodyc += "XY == " + all_cases.at(ac) + ")\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n";
								}	
							}
							else if(choice == 3)
							{
								macro_bodyc += "\t\t\t" + klee_o_t_code + "XY != " + all_cases.at(ac) + ", &assume_fail_count);\n";
							}
							else if(choice == 10)
							{
								macro_bodyc += "\t\t" + klee_sa_o_t_code + "XY != " + all_cases.at(ac) + ", &assume_fail_count);\n";
							}
							else if(choice == 20) // For k-limited klee_assume fail
							{
								if(ac != all_cases_size - 1)
								{
									macro_bodyc += "XY == " + all_cases.at(ac) + " || ";
								}
								else
								{
									macro_bodyc += "XY == " + all_cases.at(ac) + ")\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n";
								}	
							}
							else if(choice == 30)
							{
								macro_bodyc += "\t\t\t" + klee_sa_o_t_code + "XY != " + all_cases.at(ac) + ", &assume_fail_count);\n";
							}
						}

						if(choice == 1)
						{
							macro_bodyc += "\t}\n";
						}
						else if(choice != 3 && choice != 30)
						{
							macro_bodyc += "\t\tSTEP++;\n\t}\n";
						}
						else
						{
							macro_bodyc += "\t\t}\n\t\tSTEP++;\n\t}\n";
						}
						#endif
					}
				}
			}
		}	
	}

	assert(!set_tasks.empty());

	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	#if 0
	std::string str_cond = "INSTR_LINE_EC_" + std::to_string(current_line_num) + "(";

	raw_string_ostream stream(condition);

	if(cond != NULL)
	{
		cond->printPretty(stream, NULL, PrintingPolicy(LangOptions()));
		stream.flush();

		if(condition == "0")
		{
			condition  = "";
			type_str = "int ";
		}
		else
		{
			const clang::QualType qt = cond->getType();
			type_str = qt.getAsString(PrintingPolicy(LangOptions()));
			type_str += " ";
		}
	}
	else
	{
		condition  = "";

		type_str = "int ";
	}
	#endif

	#if 0
	if(cond != NULL)
	{
		std::cout << "Cond not null" << std::endl;

		cond->printPretty(stream, NULL, PrintingPolicy(LangOptions()));
		stream.flush();
	}
	else
	{
		condition  = "";
	}
	#endif

//	std::cout << "Condition: " << condition << std::endl;

	macro_defe = type_str + "INSTR_LINE_EC_" + std::to_string(current_line_num) + "(";
//	macro_defe = "int INSTR_LINE_EC_" + std::to_string(current_line_num) + "(";

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(condition == "")
	{
		str_cond = str_cond + ")";
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + macro_bodyc + "\treturn 0;\n}\n\n";
	}	
	else if(identifiers.size() > 0)
	{
		str_cond = str_cond + ", " + condition + ")";
		macro_defe = macro_defe + ", " + type_str + "XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";

//		macro_defe = macro_defe + ", int XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";
	}
	else
	{
		str_cond = str_cond + condition + ")";
		macro_defe = macro_defe + type_str + "XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";

//		macro_defe = macro_defe + "int XY)\n{\n" + macro_bodye + macro_bodyc + "\treturn XY;\n}\n\n";
	}

	#if 0
	std::cout << "macro_defe: " << macro_defe << std::endl;
	std::cout << "macro_bodyc: " << macro_bodyc << std::endl;
	std::cout << "macro_bodye: " << macro_bodye << std::endl;
	std::cout << "str_cond: " << str_cond << std::endl;
	#endif

	if(condition != "")
	{
		if(replaceExpr(cond, str_cond, astContext))
		{
			outfile << macro_defe << std::endl;
		}
	}
	else
	{
//		std::cout << "hey Der -- not cool: " << str_cond << std::endl;

		SourceLocation iloc;
		FullSourceLoc ifloc;

		if(const ForStmt *forstmt = dyn_cast<ForStmt>(stmt))
		{
			const Stmt* init = forstmt->getInit();
//			iloc = init->getExprLoc();

			if(init)
			{
				iloc = findEndLocation(init->getEndLoc(), astContext->getSourceManager(), astContext);
				ifloc = astContext->getFullLoc(iloc);

				str_cond = ";" + str_cond;

				if(ifloc.isValid())
				{
					rewriter.ReplaceText(iloc, 0, str_cond);
					outfile << macro_defe << std::endl;
				}
			}
			else
			{
				const Stmt *body = forstmt->getInc();

//				iloc = body->getBeginLoc();
				iloc =	getEndLocationFromBegin(body->getSourceRange());
//				iloc = findEndLocation(init->getEndLoc(), astContext->getSourceManager(), astContext);
				ifloc = astContext->getFullLoc(iloc);

				str_cond = "," + str_cond;

				if(ifloc.isValid())
				{
					rewriter.InsertText(iloc, str_cond, false);
//					rewriter.ReplaceText(iloc, 0, str_cond);
					outfile << macro_defe << std::endl;
				}
			}
		}
		else
		{
			str_cond = str_cond + "; ";

			rewriter.InsertText(loc, str_cond);

			outfile << macro_defe << std::endl;

			#if 0
			SourceLocation iloc;
			FullSourceLoc ifloc;

			iloc = findEndLocation(stmt->getBeginLoc(), astContext->getSourceManager(), astContext);
			ifloc = astContext->getFullLoc(iloc);

			if(ifloc.isValid())
			{
				rewriter.InsertText(iloc, str_cond);

				outfile << macro_defe << std::endl;
			}
			#endif
		}
	}

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

void handleLabelStmt(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const LabelStmt* stmt, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	std::string macro_bodye = "";	
	std::string macro_defe = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");

	std::string ident, fin_identifier = "", stmt_str;

	set<Task> set_tasks;

//	std::cout << "Label at line: " << current_line_num << std::endl;

	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

//	bool event_messages = false;
//	bool empty_messages = false;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

//		assert(!t.type); // Only Event Messages

		step_num = t.step_num;

		if(ecount == 0)
		{
			macro_bodye = getInstrumentationCode(step_num, ecount);
		}
		else
		{
			macro_bodye += getInstrumentationCode(step_num, ecount);
		}

		ecount++;

		if(t.msg == " " || t.msg == "")
		{
			if(choice != 3 && choice != 30)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;
		}
		else if(!t.type) // Event Message
		{
//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}	
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
		}
		else
		{
			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, 1);\n";
//				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
		}
	}

	assert(!set_tasks.empty());
	
	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond;

	if(fin_identifier != "")
	{
		str_cond = "(" + fin_identifier + " = INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}
	else
	{
		str_cond = "INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}

	macro_defe = "int INSTR_LINE_E_" + std::to_string(current_line_num) + "(";

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(fin_identifier != "")
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn " + fin_identifier + ";\n}\n\n";
		str_cond = str_cond + ")); ";
	}
	else
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
		str_cond = str_cond + "); ";
	}


	#if 0
	SourceLocation floc;
	FullSourceLoc floc_full;

	floc = findEndLocation(stmt->getEndLoc(), astContext->getSourceManager(), astContext);
	floc_full = astContext->getFullLoc(floc);

	if(floc_full.isValid())
	{
		rewriter.ReplaceText(floc, 0, str_cond);
	}
	#endif

	rewriter.ReplaceText(loc, 0, str_cond);

	outfile << macro_defe << std::endl;

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

void handleBreakStmt(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const BreakStmt* stmt, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	std::string macro_bodye = "";	
	std::string macro_defe = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");

	std::string ident, fin_identifier = "", stmt_str;

	set<Task> set_tasks;

//	std::cout << "Break at line: " << current_line_num << std::endl;

	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

//	bool event_messages = false;
//	bool empty_messages = false;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

//		assert(!t.type); // Only Event Messages

		step_num = t.step_num;

		if(ecount == 0)
		{
			macro_bodye = getInstrumentationCode(step_num, ecount);
		}
		else
		{
			macro_bodye += getInstrumentationCode(step_num, ecount);
		}

		ecount++;

		if(t.msg == " " || t.msg == "")
		{
			if(choice != 3 && choice != 30)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;
		}
		else if(!t.type) // Event Message
		{
//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);	
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
		}
		else
		{
			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, 1);\n";
//				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
		}
	}

	assert(!set_tasks.empty());
	
// 	Handling Event Messages

	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond;

	if(fin_identifier != "")
	{
		str_cond = "(" + fin_identifier + " = INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}
	else
	{
		str_cond = "INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}

	macro_defe = "int INSTR_LINE_E_" + std::to_string(current_line_num) + "(";

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(fin_identifier != "")
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn " + fin_identifier + ";\n}\n\n";
		str_cond = str_cond + ")); ";
	}
	else
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
		str_cond = str_cond + "); ";
	}


	rewriter.ReplaceText(loc, 0, str_cond);

	outfile << macro_defe << std::endl;

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

void handleContinueStmt(SourceLocation loc, FullSourceLoc loc_full, int current_line_num, const ContinueStmt* stmt, ASTContext *astContext)
{
	Task t;
	int step_num;
	int ecount = 0;
	std::string macro_bodye = "";	
	std::string macro_defe = "";

	std::vector<std::string> identifiers;

	std::regex reg_expr("[_a-zA-Z][_a-zA-Z0-9]*");	
	std::regex single_char("\'[_a-zA-Z0-9]\'");

	std::string ident, fin_identifier = "", stmt_str;

	set<Task> set_tasks;

//	std::cout << "Continue at line: " << current_line_num << std::endl;

	if(adjust == 1)
	{
		current_line_num--;
	}

	set_tasks = taskMap[current_line_num];

//	bool event_messages = false;
//	bool empty_messages = false;

	for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
	{
		t = *it;

//		assert(!t.type); // Only Event Messages

		step_num = t.step_num;

		if(ecount == 0)
		{
			macro_bodye = getInstrumentationCode(step_num, ecount);
		}
		else
		{
			macro_bodye += getInstrumentationCode(step_num, ecount);
		}

		ecount++;

		if(t.msg == " " || t.msg == "")
		{
			if(choice != 3 && choice != 30)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";	
			}
			else
			{
				macro_bodye += "\t\t;\n\t\tSTEP++;\n\t}\n";
			}

//			empty_messages = true;
		}
		else if(!t.type) // Event Message
		{
//			event_messages = true;

			std::sregex_iterator sc(t.msg.begin(), t.msg.end(), single_char);
			std::sregex_iterator end;

			if(sc == end)
			{
				std::sregex_iterator next(t.msg.begin(), t.msg.end(), reg_expr);

				int arg_count = 1;

				while (next != end)
				{
					std::smatch match = *next;

					ident = match.str();

					StringRef ref_ident(ident.c_str());

					if(astContext->Idents.get(ref_ident).hasMacroDefinition())
					{
//						std::cout << "Macro: " << ident << std::endl;
						next++;
						continue;
					}

					if(ident != "NULL" && ident != "true" && ident != "false" && ident != "xtmp")
					{
						if(arg_count == 1)
						{
							fin_identifier = ident;
						}

						arg_count++;

						if(find(identifiers.begin(), identifiers.end(), ident) == identifiers.end())
						{
							identifiers.push_back(ident);
						}
					}		

					next++;
				}
			}

			if(choice == 1)
			{
				macro_bodye += "\t\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
//				macro_bodye += "\t{\n\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", STEP, " + t.msg + ");\n" + macro_bodye;
//				macro_bodye += "\t" + klee_o_t_code + to_string(step_num+1) + ", ++STEP, " + t.msg + ");\n";
			}	
			else if(choice == 5)
			{
				if(ident == "xtmp") macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", 1" + ");\n" + macro_bodye;
				else macro_bodye = "\t" + klee_o_t_code + to_string(step_num+1) + ", " + t.msg + ");\n" + macro_bodye;
			}
			else if(choice == 2) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t" + klee_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}	
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20) // For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tif(!(" + t.msg + "))\n\t\t{\n\t\t\tklee_assume_sa(assume_fail_count < threshold, &assume_fail_count); assume_fail_count++;\n\t\t}\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t" + klee_sa_o_t_code + t.msg + ", &assume_fail_count );\n\t\tSTEP++;\n\t}\n";
			}
		}
		else
		{
			if(choice == 1)
			{
				macro_bodye += "\t\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, 1);\n";
//				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 4)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", STEP, 1);\n" + macro_bodye;
//				macro_bodye += "\tklee_assume_sa(" + to_string(step_num+1) + ", ++STEP, true);\n";
			}
			else if(choice == 5)
			{
				macro_bodye = "\tklee_assume_sa(" + to_string(step_num+1) + ", 1);\n" + macro_bodye;
			}
			else if(choice == 2)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 3)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 10)
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 20)// For k-limited klee_assume fail
			{
				macro_bodye += "\t{\n\t\tSTEP++;\n\t}\n";
			}
			else if(choice == 30)
			{
				macro_bodye += "\t\t\t;\n\t\tSTEP++;\n\t}\n";
			}
		}
	}

	assert(!set_tasks.empty());
	
	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::app);

	std::string str_cond;

	if(fin_identifier != "")
	{
		str_cond = "(" + fin_identifier + " = INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}
	else
	{
		str_cond = "INSTR_LINE_E_" + std::to_string(current_line_num) + "(";
	}

	//		macro_bodye += "\tSTEP = STEP + 1;\n";

	macro_defe = "int INSTR_LINE_E_" + std::to_string(current_line_num) + "(";// + macro_body;

	int pcount = 1;

	std::string ntype;

	for(std::vector<std::string>::iterator it = identifiers.begin(); it != identifiers.end(); it++)
	{
		if(name_type.find(*it) != name_type.end())
		{
			ntype = name_type[*it];
			ntype = ntype + " ";

			if(ntype == "")
			{
				continue;
			}
		}
		else
		{
			ntype = "int ";
		}	

		if(pcount == 1)
		{
			macro_defe += ntype + *it;

			str_cond += *it;
		}
		else
		{
			macro_defe += ", " + ntype + *it;

			str_cond += "," + *it;
		}

		pcount++;
	}

	if(fin_identifier != "")
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn " + fin_identifier + ";\n}\n\n";
		str_cond = str_cond + ")); ";
	}
	else
	{
		macro_defe = macro_defe + ")\n{\n" + macro_bodye + "\treturn 0;\n}\n\n";
		str_cond = str_cond + "); ";
	}

	rewriter.ReplaceText(loc, 0, str_cond);
	outfile << macro_defe << std::endl;

	outfile.close();

	gLineNo = -1;

//	taskMap.erase(current_line_num);
}

class ExampleVisitor : public RecursiveASTVisitor<ExampleVisitor> {

	private:
		ASTContext *astContext; // used for getting additional AST info

	public:
		explicit ExampleVisitor(CompilerInstance *CI) : astContext(&(CI->getASTContext())) // initialize private members
		{
			rewriter.setSourceMgr(astContext->getSourceManager(), astContext->getLangOpts());
		}

		bool VisitFunctionDecl(const FunctionDecl* func)
		{
			SourceLocation loc = func->getBeginLoc();
			FullSourceLoc FullLocation1 = astContext->getFullLoc(loc);

			clang::SourceManager &sm = astContext->getSourceManager();	

			if (FullLocation1.isValid())
			{
				if (sm.isInMainFile(loc))	
				{
					if(!func->isDefined())
					{
						return true;
					}

					if(MCount == 0)
					{
						MLoc = loc;

						FullSourceLoc mloc_full = astContext->getFullLoc(MLoc);

						//						int current_line_num = mloc_full.getExpansionLineNumber();

						if(mloc_full.isValid())
						{
							std::string inc_str = "#include \"" + include_file + "\"\n\n";
							inc_str += "#include \"klee-test-comp.c\" \n\n";

							rewriter.InsertText(MLoc, inc_str, false);
						}
					}

					MCount++;
				}
			}

			return true;
		}

		bool VisitConditionalOperator(const ConditionalOperator* Op)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = Op->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{
					const auto& parents = astContext->getParents(*Op);
					const Stmt* p_stmt;

					if(!parents.empty())
					{
						p_stmt = parents[0].get<Stmt>();

						if(p_stmt)
						{
							loc = p_stmt->getBeginLoc();
							loc_full = astContext->getFullLoc(loc);

							current_line_num = loc_full.getExpansionLineNumber();

							//							std::cout << "Conditional Op at: " << current_line_num << std::endl;
							//							std::cout << "glineNo: " << gLineNo << std::endl;

							if(current_line_num != gLineNo)
							{
								return true;
							}

//							std::cout << "Conditional Op at: " << current_line_num << std::endl;
							handleConditionalOp(loc, loc_full, current_line_num, Op, astContext);
						}
					}
				}

			}

			return true;
		}

		bool VisitVarDecl(const VarDecl *decl)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = decl->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

//					std::cout << "Var Decl at line num:" << current_line_num << std::endl;

					if(decl->hasInit())
					{
//						std::cout << "Var Decl with Init at line num:" << current_line_num << std::endl;

						const Expr* expr = decl->getInit();

						std::string e_str = "";

						if(expr && getExprString(expr, e_str))
						{
//							std::cout << "Init Expr:" << e_str << std::endl;

//							VisitExpr(expr);

							if(expr != NULL)
								expr = expr->IgnoreParens();

							if(const ParenExpr *pexpr = dyn_cast<ParenExpr>(expr)) 
//							if (isa<clang::ParenExpr>(expr))
							{
//								std::cout << "Paren expr" << std::endl;

//								const ParenExpr* a_expr = (const ParenExpr*) expr;  

								if(pexpr)
								{
									expr = pexpr->getSubExpr();

									std::string ae_str = "";
	
									if(expr && getExprString(expr, ae_str))
									{
//										std::cout << "Expr without parens: " << ae_str << std::endl;
									}
								}
							}

							if (isa<clang::ConditionalOperator>(expr))
							{
//								std::cout << "Conditional Operator" << std::endl;

								const ConditionalOperator* cOp = (const ConditionalOperator*) expr;  

								handleConditionalOp(loc, loc_full, current_line_num, cOp, astContext);
//								VisitConditionalOperator(cOp);
							}
							else if (isa<clang::UnaryOperator>(expr))
							{
//								std::cout << "Unary Operator" << std::endl;

								const UnaryOperator* uOp = (const UnaryOperator*) expr;

								handleUnaryOp(loc, loc_full, current_line_num, uOp, astContext);
//								VisitUnaryOperator(uOp);
							}
							else if (isa<clang::BinaryOperator>(expr))
							{
//								std::cout << "Binary Operator" << std::endl;

								const BinaryOperator* biOp = (const BinaryOperator*) expr;  

								handleBinaryOp(loc, loc_full, current_line_num, biOp, astContext);

								#if 0
								if (!biOp->isAssignmentOp())
								{
									handleBinaryOp(loc, loc_full, current_line_num, biOp, astContext);
								}
								else
								{
									handleVarDecl(loc, loc_full, current_line_num, decl, astContext);
								}
								#endif

//								VisitBinaryOperator(biOp);
							}
							else
							{
//								std::cout << "handleVarDecl" << std::endl;
								handleVarDecl(loc, loc_full, current_line_num, decl, astContext);
							}
						}
					}
					else
					{
//						std::cout << "Still Var Decl at line num:" << current_line_num << std::endl;

						handleVarDecl(loc, loc_full, current_line_num, decl, astContext);
					}
				}
			}

			return true;
		}

		bool VisitDeclStmt(const DeclStmt *stmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = stmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

//					std::cout << "Decl Stmt at line num: " << current_line_num << std::endl;

					dStmt = stmt;

					for (const auto *DI : stmt->decls())
					{
						const auto *V = dyn_cast<VarDecl>(DI);

						VisitVarDecl(V);

//						handleVarDecl(loc, loc_full, current_line_num, V, astContext);

//						break;
					}
				}
			}

			return true;
		}

		#if 0
		bool VisitExpr(const Expr *expr)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = expr->getExprLoc();
			loc_full = astContext->getFullLoc(loc);

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					// check if this expression contains a binary operation
					if (isa<clang::ConditionalOperator>(expr))
					{
						std::cout << "Conditional Operator" << std::endl;

						const ConditionalOperator* cOp = dyn_cast<ConditionalOperator>(expr);  

						VisitConditionalOperator(cOp);
					}
					else if (isa<clang::UnaryOperator>(expr))
					{
						std::cout << "Unary Operator" << std::endl;

						const UnaryOperator* uOp = dyn_cast<UnaryOperator>(expr);

						VisitUnaryOperator(uOp);
					}
					else if (isa<clang::BinaryOperator>(expr))
					{
						std::cout << "Binary Operator" << std::endl;

						const BinaryOperator* biOp = dyn_cast<BinaryOperator>(expr);  

						#if 0
						// get the lhs and rhs of the operator  
						const Expr* lhs = biOp->getLHS();
						const Expr* rhs = biOp->getRHS();

						// recursively visit each one
						VisitExpr(lhs);

						if(gLineNo != -1)
						{
							VisitExpr(rhs); 
						}
						#endif

//						if(gLineNo != -1)
						{
							VisitBinaryOperator(biOp);
						}
					}
				}

//				std::cout << "Unresolved" << std::endl;
			}

//			std::cout << "Unresolved" << std::endl;

			return true;
		}
		#endif

		bool VisitUnaryOperator(const UnaryOperator *Op)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = Op->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					handleUnaryOp(loc, loc_full, current_line_num, Op, astContext);
				}
			}

			return true;
		}

		bool VisitBinaryOperator(const BinaryOperator *Op)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = Op->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

//					std::cout << "Binary Op Stmt at line num: " << current_line_num << std::endl;

					if (Op->isAssignmentOp())
					{
//						return true;
					}

					checkWithinBinaryOp(loc, loc_full, current_line_num, Op, astContext);
				}
			}

			return true;
		}

		bool VisitIfStmt(const IfStmt *ifstmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = ifstmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					//					std::cout << "Recognized If-Stmt at line num: " << current_line_num << std::endl;

					const Stmt *stmt = dyn_cast<Stmt>(ifstmt); 

//					std::cout << "If-stmt at line num: " << current_line_num << std::endl;

					handleStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		bool VisitForStmt(const ForStmt *forstmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = forstmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					const Stmt *stmt = dyn_cast<Stmt>(forstmt); 

					// std::cout << "For stmt at: " << current_line_num << std::endl;

					handleStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		bool VisitWhileStmt(const WhileStmt *whilestmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = whilestmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					const Stmt *stmt = dyn_cast<Stmt>(whilestmt); 

					handleStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		bool VisitDoStmt(const DoStmt *dowhilestmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = dowhilestmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					const Stmt *stmt = dyn_cast<Stmt>(dowhilestmt); 

					handleStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		bool VisitSwitchStmt(const SwitchStmt *switchstmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = switchstmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

//					std::cout << "Switch at current line: " << current_line_num << std::endl;

					if(current_line_num != gLineNo)
					{
//						std::cout << "Switch stmt at " << gLineNo << std::endl;
					
						for (const SwitchCase *c = switchstmt->getSwitchCaseList(); c != NULL; c = c->getNextSwitchCase())
						{
							if (isa<CaseStmt>(c))
							{
								const CaseStmt *caseStmt = dyn_cast<CaseStmt>(c);

								const Stmt *stmt = dyn_cast<Stmt>(caseStmt); 

								#if 0
								std::string str;

								if(getStmtString(stmt, str, astContext))
								{
									std::cout << "Case Stmt: " << str << std::endl;		
								}
								#endif

								SourceLocation c_loc = caseStmt->getCaseLoc();
								FullSourceLoc cloc_full;
								int new_line_num;

								cloc_full= astContext->getFullLoc(c_loc);

								if(cloc_full.isValid())
								{
									new_line_num = cloc_full.getExpansionLineNumber();

									if(new_line_num != gLineNo)
									{
										continue;
									}	

									bool to_handle = false;

									set<Task> set_tasks, new_set_tasks, temp_tasks;
									set_tasks = taskMap[new_line_num];
									Task task;

									for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
									{
										task = *it;

										if(task.msg.compare(" Switch condition is true") == 0)
										{
											to_handle = true;
										}					
									}

									if(to_handle)
									{
//										std::cout << "Switch Case at " << gLineNo << std::endl;

										const Expr* lhs = caseStmt->getLHS();

										std::string lhs_str, msg;

										if(lhs != nullptr && getExprString(lhs, lhs_str))
										{
//											std::cout << "Case Stmt LHS: " << lhs_str << std::endl;

											msg = " Case " + lhs_str;

//											std::cout << "Case Stmt Message: " << msg << std::endl;

											set<Task> set_tasks, new_set_tasks, temp_tasks;
											set_tasks = taskMap[new_line_num];
											Task task;

											for(set<Task>::iterator it = set_tasks.begin(); it != set_tasks.end(); it++)
											{
												task = *it;

//												std::cout << "Task Msg: " << task.msg << std::endl;

//												assert(task.msg.compare(" Switch condition is true") == 0);

												task.line_num = current_line_num;
												task.msg = msg;	

												new_set_tasks.insert(task);
											}

											temp_tasks = taskMap[current_line_num];

											new_set_tasks.insert(temp_tasks.begin(), temp_tasks.end());

											taskMap[current_line_num] = new_set_tasks;
											taskMap.erase(new_line_num);

											gLineNo = current_line_num;

											stmt = dyn_cast<Stmt>(switchstmt); 
											handleStmt(loc, loc_full, current_line_num, stmt, astContext);
										}
									}
								}
							}
						}

						return true;
					}

//					std::cout << "Switch Stmt at " << current_line_num << std::endl;

					const Stmt *stmt = dyn_cast<Stmt>(switchstmt); 

					handleStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		bool VisitLabelStmt(const LabelStmt *stmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = stmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

//					std::cout << "Label Stmt at " << current_line_num << std::endl;

					handleLabelStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		#if 0
		bool VisitCaseStmt(const CaseStmt *stmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = stmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					std::cout << "Case Stmt at " << current_line_num << std::endl;

					#if 0
					const Stmt *astmt = dyn_cast<Stmt>(stmt);
					const auto& parents = astContext->getParents(astmt);
					const Stmt* p_stmt;

					if(!parents.empty())
					{
						p_stmt = parents[0].get<Stmt>();

						if(p_stmt)
						{
							if(const SwitchStmt *astmt = dyn_cast<SwitchStmt>(p_stmt))
							{
								std::cout << "Got the Switch Stmt" << std::endl; 
							}
						}
					}
					#endif
				}
			}

			return true;
		}

		bool VisitSwitchCase(const SwitchCase *stmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = stmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					std::cout << "Switch Case at " << current_line_num << std::endl;

					#if 0
					const Stmt *astmt = dyn_cast<Stmt>(stmt);
					const auto& parents = astContext->getParents(astmt);
					const Stmt* p_stmt;

					if(!parents.empty())
					{
						p_stmt = parents[0].get<Stmt>();

						if(p_stmt)
						{
							if(const SwitchStmt *astmt = dyn_cast<SwitchStmt>(p_stmt))
							{
								std::cout << "Got the Switch Stmt" << std::endl; 
							}
						}
					}
					#endif
				}
			}

			return true;
		}
		#endif

		bool VisitBreakStmt(const BreakStmt *stmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = stmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					handleBreakStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		bool VisitContinueStmt(const ContinueStmt *stmt)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = stmt->getBeginLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					handleContinueStmt(loc, loc_full, current_line_num, stmt, astContext);
				}
			}

			return true;
		}

		bool VisitCompoundStmt(const CompoundStmt *c_stmt)
		{
			SourceLocation loc;
                        FullSourceLoc loc_full;
                        int current_line_num;

                        loc = c_stmt->getBeginLoc();
                        loc_full = astContext->getFullLoc(loc);

                        std::string str_stmt;

                        clang::SourceManager &sm = astContext->getSourceManager();

                        if(loc_full.isValid())
                        {
                                if (sm.isInMainFile(loc))
                                {
                                        current_line_num = loc_full.getExpansionLineNumber();

                                        if(current_line_num != gLineNo)
                                        {
                                                return true;
                                        }
				
//					std::cout << "Compound Stmt at line: " << current_line_num << std::endl;

					const Stmt *stmt = c_stmt->body_back();

					if(const CallExpr* c_expr = dyn_cast<CallExpr>(stmt))
					{
						if(getExprString(c_expr, str_stmt))
						{
							if(str_stmt == "printf(\"%d\", *xtmp)")
							{
//								std::cout << "Bug location found" << std::endl;
								loc = stmt->getBeginLoc();
								loc_full = astContext->getFullLoc(loc);

								if(loc_full.isValid())
								{
									handleCallExpr(loc, loc_full, current_line_num, c_expr, astContext);
								}
							}
							#if 0
							else
							{
								std::cout << "Bug location not found. String: " << str_stmt << std::endl;
							}
							#endif

						}
						/*
						if(loc_full.isValid())
						{
							if(specialPrintf(loc, loc_full, current_line_num, c_expr, astContext))
								handleCallExpr(loc, loc_full, current_line_num, c_expr, astContext);
						}
						*/
					}
			
				}
			}

			return true;
		}

		bool VisitCallExpr(const CallExpr* c_expr)
		{
			SourceLocation loc;
			FullSourceLoc loc_full;
			int current_line_num;

			loc = c_expr->getExprLoc();
			loc_full = astContext->getFullLoc(loc);

			std::string str_stmt;

			clang::SourceManager &sm = astContext->getSourceManager();	

			if(loc_full.isValid())
			{
				if (sm.isInMainFile(loc))	
				{	
					current_line_num = loc_full.getExpansionLineNumber();

					if(current_line_num != gLineNo)
					{
						return true;
					}

					checkWithinCallExpr(loc, loc_full, current_line_num, c_expr, astContext);
				}
			}

			return true;
		}
};

#if 0
class IndexPPCallbacks : public PPCallbacks {

	public:
		IndexPPCallbacks() {}

		void MacroExpands(const Token &MacroNameTok, const MacroDefinition &MD,	SourceRange Range, const MacroArgs *Args) override 
		{
			std::cout << "Macro expands to " << MacroNameTok.getName() << std::endl;
		}

		void MacroDefined(const Token &MacroNameTok, const MacroDirective *MD) override
		{
			std::cout << "Macro defined " << MacroNameTok.getName() << std::endl;
		}

		void MacroUndefined(const Token &MacroNameTok, const MacroDefinition &MD, const MacroDirective *Undef) override
		{
			std::cout << "Macro undefined " << MacroNameTok.getName() << std::endl;
		}
};

class IndexASTConsumer : public ASTConsumer
{
	private:
		IndexPPCallbacks pp_calls;

	public:
		// override the constructor in order to pass CI
		explicit IndexASTConsumer(CompilerInstance *CI) //: pp_calls(new IndexPPCallbacks()) // initialize the visitor
		{ 
			pp_calls = new IndexPPCallbacks();
//			matcher.addMatcher(clang::ast_matchers::VarDecl);
		}

		#if 0
		// override this to call our ExampleVisitor on the entire source file
		virtual void HandleTranslationUnit(ASTContext &Context)
		{
			/* we can use ASTContext to get the TranslationUnitDecl, which is a single Decl that collectively represents the entire source file */

//			visitor->TraverseDecl(Context.getTranslationUnitDecl());
		}
		#endif	
};


class IndexAction : public ASTFrontendAction
{
	public:
		IndexAction() {}

	protected:
		std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance &CI,
				StringRef InFile) override {
			Preprocessor &PP = CI.getPreprocessor();
			PP.addPPCallbacks(std::unique_ptr<IndexPPCallbacks>());
//			return std::make_unique<IndexPPCallbacks>(); //createIndexASTConsumer(CI);
			return std::make_unique<IndexASTConsumer>(&CI);
		}

		bool BeginSourceFileAction(clang::CompilerInstance &CI) override {
			CI.getPreprocessor().addPPCallbacks(std::make_unique<IndexPPCallbacks>());
			return true;
		}

		void EndSourceFileAction() override {
			FrontendAction::EndSourceFileAction();
//			finish();
		}
};
#endif

class ExampleASTConsumer : public ASTConsumer
{
	private:
		ExampleVisitor *visitor; // doesn't have to be private

	public:
		// override the constructor in order to pass CI
		explicit ExampleASTConsumer(CompilerInstance *CI) : visitor(new ExampleVisitor(CI)) // initialize the visitor
		{ 
//			matcher.addMatcher(clang::ast_matchers::VarDecl);
		}

		// override this to call our ExampleVisitor on the entire source file
		virtual void HandleTranslationUnit(ASTContext &Context)
		{
			/* we can use ASTContext to get the TranslationUnitDecl, which is a single Decl that collectively represents the entire source file */

			visitor->TraverseDecl(Context.getTranslationUnitDecl());
		}
};

class ExampleFrontendAction : public ASTFrontendAction
{
	public:

		#if 0
		void EndSourceFileAction() override
		{
			SourceManager &SM = rewriter.getSourceMgr();
			llvm::errs() << "** EndSourceFileAction for: " << SM.getFileEntryForID(SM.getMainFileID())->getName() << "\n";

			std::error_code error_code;
			llvm::raw_fd_ostream outFile(source_file.c_str(), error_code, llvm::sys::fs::F_None);
			rewriter.getEditBuffer(SM.getMainFileID()).write(outFile); // --> this will write the result to outFile
//		rewriter.getEditBuffer(rewriter.getSourceMgr().getMainFileID()).write(errs());
			outFile.close();
		}
		#endif

		std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance &CI, StringRef file) override
		{
//			Preprocessor &PP = CI.getPreprocessor();
//			PP.addPPCallbacks(std::unique_ptr<IndexPPCallbacks>());

			rewriter.setSourceMgr(CI.getSourceManager(), CI.getLangOpts());

			return std::make_unique<ExampleASTConsumer>(&CI);
//			return std::make_unique<ExampleASTConsumer>(rewriter, &CI.getASTContext());
		}
};

#if 0
class TrackMacro : public PPCallbacks
{ 
	public:             
		void MacroExpands(const Token &MacroNameTok, const MacroInfo* MI, SourceRange Range)
		{
			std::cout<<"Macro expands to"<<MacroNameTok.getRawIdentifierData();
		}
		~TrackMacro(){}
};
#endif

class VarDeclTypes : public MatchFinder::MatchCallback {
public:
  virtual void run(const MatchFinder::MatchResult &Result) {
    if (const VarDecl *VD =
            Result.Nodes.getNodeAs<clang::VarDecl>("vardecl")) {

      // If it comes from a macro expansion in the SystemHeaders, forget
      // about it. This handles the case of `NULL`.
      auto &SourceManager = *Result.SourceManager;
      if (SourceManager.isInSystemMacro(VD->getBeginLoc()))
        return;

      const clang::QualType qt = VD->getType();
      string type_str;

      type_str = qt.getAsString(PrintingPolicy(LangOptions()));

      name_type[VD->getQualifiedNameAsString()] = type_str;
    }
  }
};

void gather_info(int argc, const char** argv)
{
	static llvm::cl::OptionCategory VarDeclCategory("vardecl-type-matcher options");

	CommonOptionsParser OptionsParser(argc, argv, VarDeclCategory);

	VarDeclTypes VDTypes;
	ClangTool ToolVD(OptionsParser.getCompilations(), OptionsParser.getSourcePathList());

	MatchFinder Finder;

	#if 1
	Finder.addMatcher(
        clang::ast_matchers::varDecl(
        clang::ast_matchers::hasParent(
        clang::ast_matchers::functionDecl(
        ))).bind("vardecl"), &VDTypes);
	#endif

//	Finder.addMatcher(clang::ast_matchers::varDecl().bind("vardecl"), &VDTypes);

	ToolVD.run(newFrontendActionFactory(&Finder).get());
}

StatementMatcher sm = stmt(hasParent(declStmt()),
                           hasDescendant(callExpr()));

#if 0
void collect_macros(int argc, const char** argv)
{
	static llvm::cl::OptionCategory MacroCategory("macro options");

	CommonOptionsParser OptionsParser(argc, argv, MacroCategory);

	ClangTool Tool(OptionsParser.getCompilations(), OptionsParser.getSourcePathList());

	Tool.run(newFrontendActionFactory<IndexAction>().get());
}
#endif

int main(int argc, const char **argv)
{
//	Parse the command-line args passed to your code,

	std::vector<std::string> vec_src_files; // Source code files that need to be instrumented
	std::vector<std::string> vec_trace_files; // Instrumentation hints
	std::string f_arg, sl_arg, l_arg; // The constant arguments -- First, second-last and last in the command line argument list

	int num_src_files;
	int num_files = 0;

	for(num_src_files = 1; num_src_files < argc; num_src_files+=2)
	{
//		std::cout << "num_src_files: " << num_src_files << std::endl;
//		std::cout << "argv[num_src_files]: " << argv[num_src_files] << std::endl;

		if(strcmp(argv[num_src_files+1], "--") != 0)
		{
//			if(num_src_files%2 == 1)
			{
//				std::cout << "Source File" << std::endl;

				vec_src_files.push_back(argv[num_src_files]);
				vec_trace_files.push_back(argv[num_src_files+1]);
				num_files++;
			}	
		}
		else
		{
			break;
		}
	}

//	std::cout << "num_files: " << num_files << std::endl;

	int my_argc = 2;
	const char* my_argv[50];

	my_argv[0] = argv[0];
	choice = atoi(argv[num_src_files]);

	for(int i = num_src_files+1; i < argc; i++)
	{
//		std::cout << "my_argc: " << my_argc << std::endl;
//		std::cout << "i: " << i << std::endl;
//		std::cout << "argv[i]: " << argv[i] << std::endl;

		my_argv[my_argc++] = argv[i];
	}

	std::cout << "Number of files for instrumentation: " << num_files << std::endl;

//	std::cout << "my_argv[0]: " << my_argv[0] << " my_argv[2]: " << my_argv[2] << " my_argv[3]: " << my_argv[3] << std::endl;

	srand(SEED);

	const char *trace_file;
	const char *src_file;

	std::cout << "Instrumentation Type: " <<  choice << std::endl;

	int result;
	int count;
	std::string delim = ":";
	std::string key = "/";
	std::string temp_name1, temp_name2;
	std::string source_file;

	source_file = vec_src_files.at(0);
	std::size_t found = source_file.rfind(key);
	if (found != std::string::npos)
	{
		temp_name1 = source_file.substr(0, found);
		temp_name2 = source_file.substr(found+1, source_file.length()-1);

		new_include_file = temp_name1 + "/inst-" + temp_name2;
		include_file = "inst-" + temp_name2;
	}

	std::cout << "Include File: " << new_include_file << std::endl;

	ofstream outfile;
	outfile.open(new_include_file.c_str(), std::ofstream::out);

	std::string step_str;

	if(choice == 5)
	{
		step_str = "#include \"klee/klee.h\"\n\n";
	}
	else
	{
		step_str = "#include \"klee/klee.h\"\nint STEP = 0;\n\n";
	}

	outfile << step_str << std::endl;

	if(choice == 2 || choice == 20)
	{
		std::string fail_count = "int threshold = 3;\n\n";
		outfile << fail_count << std::endl;

	}

	outfile.close();

	for(int i = 0; i < num_files; i++) // Instrumenting each file
	{
		source_file = vec_src_files.at(i);

		src_file = source_file.c_str();
		trace_file = vec_trace_files.at(i).c_str();

		std::cout << "Instrumenting Source File " << src_file << " using Trace File " << trace_file << std::endl;

		my_argv[1] = src_file;	

//		std::cout << "my_argv[1]: " << my_argv[1] << std::endl;

		// Reading the trace file and updating the task_map data structure

		std::ifstream infile(trace_file);

		std::string line;

		while (std::getline(infile, line))
		{
			auto start = 0U;
			auto end = line.find(delim);

//			std::cout << line << std::endl;

			count = 1;
			Task t;

			while (end != std::string::npos)
			{
				if(count == 1)
				{
					t.line_num = atoi(line.substr(start, end - start).c_str());
//					std::cout << "Line num: " << t.line_num << std::endl;
				}
				else if(count == 2)
				{
					t.step_num = atoi(line.substr(start, end - start).c_str());
//					std::cout << "Step num: " << t.step_num << std::endl;
				}
				else if(count == 3)
				{
					if(atoi(line.substr(start, end - start).c_str()) == 1)
					{
//						std::cout << "Control" << std::endl;
						t.type = true;
					}
					else
					{
//						std::cout << "Event" << std::endl;
						t.type = false;
					}	
				}
				else if(count == 4)
				{
					t.msg = line.substr(start, end - start).c_str();
				}

				count++;

				start = end + delim.length();
				end = line.find(delim, start);
			}

			t.msg = line.substr(start, end);

			set<Task> temp_tasks;

			if(taskMap.find(t.line_num) != taskMap.end())
			{
				temp_tasks = taskMap[t.line_num];

				temp_tasks.insert(t);

				taskMap[t.line_num] = temp_tasks;
			}
			else
			{
				temp_tasks.insert(t);

				taskMap[t.line_num] = temp_tasks;
			}

		}

//		std::cout << "Done with parsing tracefile" << std::endl;

//		printTaskMap();

		int size = taskMap.size();

		map<int, set<Task> > tempTaskMap = taskMap;

		gather_info(my_argc, my_argv);
//		collect_macros(my_argc, my_argv);

		llvm::cl::OptionCategory MyToolCategory("my-tool options");

		CommonOptionsParser op(my_argc, my_argv, MyToolCategory);

//		create a new Clang Tool instance (a LibTooling environment)
		ClangTool Tool(op.getCompilations(), op.getSourcePathList());

//		run the Clang Tool, creating a new FrontendAction (explained below)

		for(map<int, set<Task> >::iterator it = tempTaskMap.begin(); it != tempTaskMap.end(); it++)
		{
			adjust = 0;

			gLineNo = it->first;

			// std::cout << "Processing Stmt with line num: " << gLineNo << std::endl;

//			printTask(*(it->second.begin()));

			result = Tool.run(newFrontendActionFactory<ExampleFrontendAction>().get());

			if(gLineNo != -1)
			{
				adjust = 1;

				gLineNo++;

//				std::cout << "Adjusting the Line number to " << gLineNo << std::endl;

				result = Tool.run(newFrontendActionFactory<ExampleFrontendAction>().get());
			}

//			std::cout << "Processed Stmt with line num: " << gLineNo << std::endl;
		}

		if(size > 0)
		{
			std::error_code error_code;
			llvm::raw_fd_ostream outFile(source_file.c_str(), error_code, llvm::sys::fs::F_None);
			rewriter.getEditBuffer(rewriter.getSourceMgr().getMainFileID()).write(outFile);
			outFile.close();
		}

		taskMap.clear();
	}

	return result;
}
