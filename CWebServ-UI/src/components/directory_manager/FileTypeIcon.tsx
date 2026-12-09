import { Folder } from 'lucide-react';
import { FileIcon, defaultStyles } from 'react-file-icon';

export default function FileTypeIcon({ mimetype }: { mimetype: string }) {


    const pattern = /\w+\/(\w+)/gm
    const match = pattern.exec(mimetype)
    const ext = match && match.length > 1 ? match[1] : "";


    return <div className='icon'>
        {mimetype && mimetype === "DIR" ? <Folder size={40} /> : <FileIcon extension={ext} style={{ width: "9px", height: "11px" }} {...defaultStyles[ext]} />}
    </div>;
}
