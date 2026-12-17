"""Connect V5.03's text widget wizard and F4 to the active modal document."""
import re


def output(f, s):
    if f.path!="Adam/DolDoc/DocWidgetWiz.HC" or not f.name.startswith("EdIns"):
        return s
    # On the CD the editor is DocPut. Here its CDoc survives while a
    # modal menu borrows the screen. Route partial $ commands to the same
    # cursor even when a widget spans several ISO print statements.
    if f.name=="EdInsTree":
        return s.replace("DocPrintAtomic(DocPut,", "DocPrintAtomic(target,").replace(
            "  U8 *st1,", "  CDoc *target=macro_editor_doc;if(!target)target=DocPut;\n  U8 *st1,")
    if f.name=="EdInsBin":
        # Capture before opening the nested form. All three resources
        # (IB, IS and SP) resolve BI against the document at the cursor.
        s=s.replace("  CEdBin *e=", "  CDoc *target=macro_editor_doc;if(!target)target=DocPut;\n  CEdBin *e=")
        s=s.replace("DocBinFindNum(DocPut,", "DocBinFindNum(target,")
        return re.sub(r'(?ms)^([ \t]*)("\$\$%Z.*?);',r'\1DocPrintPartial(target,\2);',s)
    return re.sub(r'(?m)^([ \t]*)("[^\n]+);$',
        r'\1{if(macro_editor_doc)DocPrintPartial(macro_editor_doc,\2);else \2;}',s)


def chooser(keys,form):
    # DocPutKey's modal popup is called from the key loop that owns
    # GetKey. FileMgr returns a caller-owned string and restores Cd.
    body=keys[keys.index("case SC_F4:"):keys.index("case SC_F5:")]
    body=body[body.index("DocUnlock(doc);"):body.rindex("break;")]
    body=body[:body.rindex("}")].replace("DocUnlock(doc);","PortFormPaint(doc,origin,TRUE);")
    body=body.replace("DocLock(doc);","")
    if form:
        # This port's form data entry uses PortFormEdit for every
        # character, including the temporary cursor terminator.
        body=body.replace('DocPrintPartial(doc,"%s",st);',"""n=StrLen(st);
            if(n<=doc_e->len)for(i=0;i<n;i++)PortFormEdit(doc,st[i],0);""")
    return body
