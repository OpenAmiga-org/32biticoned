
#include <string.h>
#include <stdio.h>
#include <libraries/asl.h>
#include <intuition/intuition.h>
#include <proto/dos.h>
#include <proto/asl.h>

char *RequestFile( struct Window *parentwin, BOOL savemode, char *drawer, char *iconname )
{
        struct FileRequester *req;
        BOOL result=FALSE;
        static char name[256];
        int i;

        if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) != NULL)
        {
                if (IAsl->AslRequestTags((APTR)req, ASLFR_Window, parentwin, ASLFR_DoSaveMode, savemode, ASLFR_InitialPattern, "#?.info", ASLFR_InitialDrawer, drawer, TAG_DONE))
                {
                    strcpy(name, req->fr_Drawer);
                    strcpy(drawer, name);
                    strcpy(iconname, req->fr_File);
                    IDOS->AddPart(name, req->fr_File, 255);
                    for (i = strlen(name) - 1; i >= 0; i--)
                        if (name[ i ] == '.')
                        {
                                name[ i ] = '\0';
                                break;
                        }
                    result = TRUE;
                }
                IAsl->FreeAslRequest((APTR)req);
        }
        else
                printf("Cannot allocate ASL Request.\n");
        if (result)
                return name;
        else
                return NULL;
}

char *RequestPicFile( struct Window *parentwin, BOOL savemode, char *drawer )
{
        struct FileRequester *req;
        BOOL result=FALSE;
        static char name[256];

        if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) != NULL)
        {
                if (IAsl->AslRequestTags((APTR)req, ASLFR_Window, parentwin, ASLFR_DoSaveMode, savemode, ASLFR_InitialDrawer, drawer, TAG_DONE))
                {
                        strcpy(name, req->fr_Drawer);
                        strcpy(drawer, name);
                IDOS->AddPart(name, req->fr_File, 255);
                result = TRUE;
                }
                IAsl->FreeAslRequest((APTR)req);
        }
        else
                printf("Cannot allocate ASL Request.\n");
        if (result)
                return name;
        else
                return NULL;
}

/* A project file (.iconproject); initial is the suggested file name. */
char *RequestProjectFile( struct Window *parentwin, BOOL savemode, char *drawer, const char *initial )
{
        struct FileRequester *req;
        BOOL result=FALSE;
        static char name[1024];

        if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) != NULL)
        {
                if (IAsl->AslRequestTags((APTR)req, ASLFR_Window, parentwin, ASLFR_DoSaveMode, savemode,
                        ASLFR_TitleText, savemode ? "Save project" : "Load project",
                        ASLFR_DoPatterns, TRUE, ASLFR_InitialPattern, "#?.iconproject",
                        ASLFR_InitialDrawer, drawer, ASLFR_InitialFile, initial, TAG_DONE))
                {
                        strcpy(name, req->fr_Drawer);
                        strcpy(drawer, name);
                        IDOS->AddPart(name, req->fr_File, sizeof(name) - 1);
                        result = req->fr_File[0] != '\0';
                }
                IAsl->FreeAslRequest((APTR)req);
        }
        if (result)
                return name;
        else
                return NULL;
}
