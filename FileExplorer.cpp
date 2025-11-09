#include <iostream>
#include <filesystem>
#include <vector>
#include <string>
#include <ncurses.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <system_error>

namespace fs = std::filesystem;

struct FileItem {
    std::string name;
    bool isDir;
    uintmax_t size;
    std::string perms; // kept for perms editing feature, but not displayed in list
};

std::string permsToString(fs::perms p) {
    std::string s = "---------";
    s[0]=(p&fs::perms::owner_read )!=fs::perms::none?'r':'-';
    s[1]=(p&fs::perms::owner_write)!=fs::perms::none?'w':'-';
    s[2]=(p&fs::perms::owner_exec )!=fs::perms::none?'x':'-';
    s[3]=(p&fs::perms::group_read )!=fs::perms::none?'r':'-';
    s[4]=(p&fs::perms::group_write)!=fs::perms::none?'w':'-';
    s[5]=(p&fs::perms::group_exec )!=fs::perms::none?'x':'-';
    s[6]=(p&fs::perms::others_read)!=fs::perms::none?'r':'-';
    s[7]=(p&fs::perms::others_write)!=fs::perms::none?'w':'-';
    s[8]=(p&fs::perms::others_exec )!=fs::perms::none?'x':'-';
    return s;
}

fs::perms octalToPerms(int n){
    fs::perms p=fs::perms::none;
    int o=(n/100)%10,g=(n/10)%10,ot=n%10;
    auto add=[&](int t,fs::perms r,fs::perms w,fs::perms x){
        if(t&4)p|=r; if(t&2)p|=w; if(t&1)p|=x;
    };
    add(o,fs::perms::owner_read,fs::perms::owner_write,fs::perms::owner_exec);
    add(g,fs::perms::group_read,fs::perms::group_write,fs::perms::group_exec);
    add(ot,fs::perms::others_read,fs::perms::others_write,fs::perms::others_exec);
    return p;
}

class TuiExplorer{
    fs::path currentPath;
    std::vector<FileItem> entries;
    int sel=0;
    fs::path clipboardPath;
    bool isCopy=false,isCut=false;

public:
    TuiExplorer(){ currentPath=fs::current_path(); loadDir(); }

    void loadDir(){
        entries.clear();
        std::error_code ec;
        for(auto it = fs::directory_iterator(currentPath, ec);
            !ec && it!=fs::end(it); ++it)
        {
            const auto &e = *it;
            FileItem i;
            i.name=e.path().filename().string();
            i.isDir=e.is_directory();
            std::error_code fec;
            i.size=e.is_regular_file(fec)?e.file_size(fec):0;
            std::error_code sec;
            i.perms=permsToString(fs::status(e.path(), sec).permissions());
            entries.push_back(i);
        }
        std::sort(entries.begin(),entries.end(),[](const FileItem&a,const FileItem&b){
            if(a.isDir!=b.isDir) return a.isDir>b.isDir;
            return a.name<b.name;
        });
        if(sel >= (int)entries.size()) sel = std::max(0,(int)entries.size()-1);
        if(entries.empty()) sel=0;
    }

    // Draw an inner horizontal rule from x=1 to x=cols-2 
    void hrInner(int y, int cols, chtype ch=ACS_HLINE) {
        for(int x=1; x<=cols-2; ++x) mvaddch(y, x, ch);
    }

    // Draw outer border and title centered in the top border
    void drawFrame(int rows, int cols, const std::string& title){
        // Outer border
        mvaddch(0,0,ACS_ULCORNER);
        mvaddch(0,cols-1,ACS_URCORNER);
        mvaddch(rows-1,0,ACS_LLCORNER);
        mvaddch(rows-1,cols-1,ACS_LRCORNER);
        for(int x=1;x<cols-1;++x){ mvaddch(0,x,ACS_HLINE); mvaddch(rows-1,x,ACS_HLINE); }
        for(int y=1;y<rows-1;++y){ mvaddch(y,0,ACS_VLINE); mvaddch(y,cols-1,ACS_VLINE); }

        // Title centered in top border line
        int tx = std::max(1, (cols-(int)title.size())/2);
        for(size_t i=0;i<title.size() && tx+(int)i<cols-1;i++){
            mvaddch(0, tx+(int)i, title[i]);
        }
    }

    void render(const std::string &msg=""){
        clear();
        int rows,cols; getmaxyx(stdscr,rows,cols);

        attron(COLOR_PAIR(2)|A_BOLD);
        drawFrame(rows, cols, " FILE EXPLORER ");
        attroff(COLOR_PAIR(2)|A_BOLD);

        // Path bar 
        std::string pathStr = "Path: " + currentPath.string();
        if((int)pathStr.size() > cols-4) pathStr = pathStr.substr(0, cols-7) + "...";
        attron(COLOR_PAIR(7)); // distinct background for path bar
        mvhline(1, 1, ' ', cols-2);
        mvprintw(1, 2, "%s", pathStr.c_str());
        attroff(COLOR_PAIR(7));

       
        hrInner(2, cols, ACS_HLINE);

      
        int listTop = 3;               
        int infoTop = rows - 6;        // info line
        int menuTop = rows - 4;        // first menu line
        int listRows = std::max(0, infoTop - listTop);

        for(int i=0;i<(int)entries.size() && i<listRows;i++){
            int y = listTop + i;
            
            mvhline(y, 1, ' ', cols-2);

            if(i==sel) attron(A_REVERSE|COLOR_PAIR(3));
            if(entries[i].isDir) attron(COLOR_PAIR(5)); else attron(COLOR_PAIR(1));

            std::string display = entries[i].isDir ? (entries[i].name + "/") : entries[i].name;

            //  columns: Name | Size
           
            int innerWidth = cols - 2 - 2; 
            int nameWidth = std::max(10, innerWidth - 14); 
            if((int)display.size() > nameWidth) display = display.substr(0, nameWidth-3) + "...";

            // Name (left), Size (right-aligned 12 width)
            mvprintw(y, 2, "%-*s  %12llu",
                     nameWidth, display.c_str(),
                     (unsigned long long)entries[i].size);

            if(entries[i].isDir) attroff(COLOR_PAIR(5)); else attroff(COLOR_PAIR(1));
            if(i==sel) attroff(A_REVERSE|COLOR_PAIR(3));
        }

        // Info / status line 
        attron(COLOR_PAIR(6));
        mvhline(infoTop, 1, ' ', cols-2);
        mvprintw(infoTop, 2, "Info: %s", msg.c_str());
        attroff(COLOR_PAIR(6));

        
        attron(COLOR_PAIR(4)|A_BOLD);
        hrInner(menuTop-1, cols, ACS_HLINE);
        mvhline(menuTop,   1, ' ', cols-2);
        mvhline(menuTop+1, 1, ' ', cols-2);
        mvhline(menuTop+2, 1, ' ', cols-2);
        mvprintw(menuTop,   2, "Move: UP/DOWN   Open: ENTER   Back: LEFT   Find: /");
        mvprintw(menuTop+1, 2, "New: n   Mkdir: m   Rename: r   Delete: d   Perms: p");
        mvprintw(menuTop+2, 2, "Copy: c   Cut: x   Paste: v   Quit: q");
        attroff(COLOR_PAIR(4)|A_BOLD);

        refresh();
    }

    void setClipboard(bool cpy){
        if(entries.empty()) return;
        clipboardPath=currentPath/entries[sel].name;
        isCopy=cpy; isCut=!cpy;
    }

    void doPaste(){
        if(clipboardPath.empty()) return;
        fs::path dest=currentPath/clipboardPath.filename();
        std::error_code ec;
        if(fs::exists(dest,ec)){ render("Target already exists."); return;}
        if(isCopy){
            fs::copy(clipboardPath,dest,fs::copy_options::recursive|fs::copy_options::overwrite_existing,ec);
        } else if(isCut){
            fs::rename(clipboardPath,dest,ec);
        }
        if(ec) render("Operation failed.");
        else {
            render(isCopy?"Copied.":"Moved.");
            if(isCut) clipboardPath.clear();
        }
        loadDir();
    }

    void find(){
        echo(); char q[256]{0};
        mvprintw(LINES-8,2,"Enter search term: ");
        getstr(q); noecho();
        clear(); int line=2;
        mvprintw(0,2,"Search results for '%s':",q);
        std::error_code ec;
        for(auto it = fs::recursive_directory_iterator(currentPath, ec);
            !ec && it!=fs::end(it); ++it)
        {
            if(it->path().filename().string().find(q)!=std::string::npos){
                mvprintw(line++,2,"%s",it->path().string().c_str());
                if(line>=LINES-2){ mvprintw(line,2,"--More--"); getch(); clear(); line=2; }
            }
        }
        mvprintw(line+1,2,"Press any key to return...");
        getch(); loadDir();
    }

    void editPerms(){
        if(entries.empty()) return;
        clear();
        mvprintw(0,2,"Common permission codes:");
        mvprintw(1,4,"644 = rw-r--r--   (Owner read/write, others read)");
        mvprintw(2,4,"600 = rw-------   (Owner only)");
        mvprintw(3,4,"755 = rwxr-xr-x   (Owner rwx, group/world r-x)");
        mvprintw(4,4,"700 = rwx------   (Owner only)");
        mvprintw(5,4,"777 = rwxrwxrwx   (Everyone full)");
        mvprintw(7,2,"Enter numeric permission (e.g., 755): ");
        echo(); char buf[16]{0}; getstr(buf); noecho();
        int val=atoi(buf);
        std::error_code ec;
        fs::permissions(currentPath/entries[sel].name,octalToPerms(val),fs::perm_options::replace,ec);
        render(ec ? "Permission change failed." : "Permissions updated.");
        loadDir();
    }

    void run(){
        initscr(); noecho(); keypad(stdscr,TRUE); curs_set(0); start_color();

        init_pair(1,COLOR_WHITE,COLOR_BLACK);   // files
        init_pair(2,COLOR_YELLOW,COLOR_BLACK);  // title/border accent
        init_pair(3,COLOR_BLACK,COLOR_CYAN);    // selection
        init_pair(4,COLOR_GREEN,COLOR_BLACK);   // menu
        init_pair(5,COLOR_BLUE,COLOR_BLACK);    // directories
        init_pair(6,COLOR_MAGENTA,COLOR_BLACK); // info line
        init_pair(7,COLOR_BLACK,COLOR_YELLOW);  // path bar

        render("Ready.");
        int ch;
        while((ch=getch())!='q'){
            switch(ch){
                case KEY_UP: if(sel>0)sel--; break;
                case KEY_DOWN: if(sel<(int)entries.size()-1)sel++; break;
                case 10: if(!entries.empty()&&entries[sel].isDir){ currentPath/=entries[sel].name; loadDir(); } break;
                case KEY_LEFT: if(currentPath.has_parent_path()){ currentPath=currentPath.parent_path(); loadDir(); } break;
                case 'n': {
                    echo(); char f[256]{0}; mvprintw(LINES-8,2,"New file name: "); getstr(f); noecho();
                    if(f[0]) { std::ofstream(currentPath/f); loadDir(); render("File created."); }
                    break;
                }
                case 'm': {
                    echo(); char d[256]{0}; mvprintw(LINES-8,2,"New directory name: "); getstr(d); noecho();
                    if(d[0]) { std::error_code ec; fs::create_directory(currentPath/d, ec); loadDir(); render(ec? "Directory create failed." : "Directory created."); }
                    break;
                }
                case 'r': {
                    if(entries.empty()) break;
                    echo(); char n[256]{0}; mvprintw(LINES-8,2,"Rename to: "); getstr(n); noecho();
                    if(n[0]) { std::error_code ec; fs::rename(currentPath/entries[sel].name,currentPath/n, ec); loadDir(); render(ec? "Rename failed." : "Renamed."); }
                    break;
                }
                case 'd': {
                    if(entries.empty()) break;
                    std::error_code ec; fs::remove_all(currentPath/entries[sel].name, ec);
                    loadDir(); render(ec? "Delete failed." : "Deleted.");
                    break;
                }
                case 'c': setClipboard(true);  render("Copied to clipboard."); break;
                case 'x': setClipboard(false); render("Cut to clipboard.");    break;
                case 'v': doPaste(); break;
                case '/': find(); break;
                case 'p': editPerms(); break;
                default: break;
            }
            render();
        }
        endwin();
    }
};

int main(){ TuiExplorer e; e.run(); return 0; }
