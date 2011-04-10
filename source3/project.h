
#ifndef PROJECT_H
#define PROJECT_H

#include <string.h>
#include <workbench/icon.h>
#include <workbench/workbench.h>

#define SUCCESS 0
#define FAILURE -1

class CProject
{
private:
        char m_name[256];
        struct DiskObject *m_dobj;
        struct BitMap *m_bm[2], *m_alphabm[2];
        uint32 m_width, m_height;
        int LoadIcon();
public:
        CProject()
        {
                m_name[0] = '\0';
                m_dobj = NULL;
                m_bm[0] = m_bm[1] = NULL;
        }
        int LoadDefaultIcon(int type);
        int LoadDiskIcon(char *name);
        int LoadBitMappedIcon();
        int LoadPaletteMappedIcon();
        int SaveIcon(char *name);
        int LoadImage(char *name, int state, struct Screen *pubs);
        void FreeIcon();
        void SetName(char *name)
        {
                strcpy(m_name, name);
        }
        char *GetName()
        {
                return m_name;
        }
        uint32 GetWidth()
        {
            return m_width;
        }
        uint32 GetHeight()
        {
            return m_height;
        }
        void SetWidth(uint32 width)
        {
            m_width = width;
        }
        void SetHeight(uint32 height)
        {
            m_height = height;
        }
        struct BitMap *GetBitMap(int state)
        {
            return m_bm[state];
        }
        struct BitMap *GetAlphaBitMap(int state)
        {
            return m_alphabm[state];
        }
        void CopyImage(int state);
        void MoveLeft(int state);
        void MoveRight(int state);
        void MoveUp(int state);
        void MoveDown(int state);
};

#endif

