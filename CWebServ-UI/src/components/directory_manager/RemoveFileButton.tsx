import { useContext } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider"
import { Button } from "react-bootstrap"
import { deleteFile } from "../../utils/RequestUtils"


export default function RemoveFileButton({ filePath }) {
    const {  deleteFile:delFileLocal  } = useContext(FileTreeContext)

    return <Button onClick={(e) => {
        e.stopPropagation()
        delFileLocal(filePath)
        deleteFile(filePath);
    }}>X</Button>

}
